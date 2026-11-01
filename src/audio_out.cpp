#include "audio_out.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <string.h>
#include <atomic>

#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

// 2 s (unites de 100 ns) : reserve contre les irregularites du reseau. La lecture ne
// demarre qu'une fois le tampon plein.
static const REFERENCE_TIME kBufferDuration = 20000000;

template <class T> static void SafeRelease(T*& p)
{
    if (p) {
        p->Release();
        p = nullptr;
    }
}

// Previent quand Windows change de sortie par defaut (casque branche, choix de
// l'utilisateur...). Appele par Windows depuis un autre thread.
class DeviceWatcher final : public IMMNotificationClient {
public:
    std::atomic<bool> changed{false};

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG n = --refs_;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** p) override
    {
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IMMNotificationClient)) {
            *p = static_cast<IMMNotificationClient*>(this);
            AddRef();
            return S_OK;
        }
        *p = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override
    {
        if (flow == eRender && role == eConsole) changed = true;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    std::atomic<ULONG> refs_{1};
};

AudioOut::~AudioOut()
{
    Close();
    if (enumerator_ && watcher_) enumerator_->UnregisterEndpointNotificationCallback(watcher_);
    SafeRelease(watcher_);
    SafeRelease(enumerator_);
}

bool AudioOut::Open(float volume)
{
    Close();
    if (volume >= 0) level_ = volume;
    HRESULT hr = S_OK;
    if (!enumerator_) {
        hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              __uuidof(IMMDeviceEnumerator), (void**)&enumerator_);
        if (FAILED(hr)) return false;
        watcher_ = new DeviceWatcher;
        if (FAILED(enumerator_->RegisterEndpointNotificationCallback(watcher_))) SafeRelease(watcher_);
    }
    if (watcher_) watcher_->changed = false;
    IMMDevice* device = nullptr;
    hr = enumerator_->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    if (SUCCEEDED(hr)) hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client_);
    SafeRelease(device);

    if (SUCCEEDED(hr)) {
        WAVEFORMATEX wf = {};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = kChannels;
        wf.nSamplesPerSec = kRate;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = kChannels * 2;
        wf.nAvgBytesPerSec = kRate * wf.nBlockAlign;
        hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                 kBufferDuration, 0, &wf, nullptr);
    }
    UINT32 frames = 0;
    if (SUCCEEDED(hr)) hr = client_->GetBufferSize(&frames);
    if (SUCCEEDED(hr)) hr = client_->GetService(__uuidof(IAudioRenderClient), (void**)&render_);
    if (FAILED(hr)) {
        Close();
        return false;
    }
    bufferFrames_ = frames;
    if (SUCCEEDED(client_->GetService(__uuidof(ISimpleAudioVolume), (void**)&volume_)) && level_ >= 0)
        volume_->SetMasterVolume(level_, nullptr);
    return true;
}

void AudioOut::Close()
{
    // On retient le volume, qui a pu etre change dans le melangeur de Windows.
    float level = 0;
    if (volume_ && SUCCEEDED(volume_->GetMasterVolume(&level))) level_ = level;
    if (client_ && started_) client_->Stop();
    started_ = false;
    SafeRelease(volume_);
    SafeRelease(render_);
    SafeRelease(client_);
}

bool AudioOut::Write(const int16_t* data, int frames, HANDLE stopEvent)
{
    while (frames > 0) {
        if (watcher_ && watcher_->changed) return false;
        UINT32 padding = 0;
        if (FAILED(client_->GetCurrentPadding(&padding))) return false;
        UINT32 avail = bufferFrames_ - padding;
        if (avail == 0) {
            // Tampon plein : on demarre la lecture (le premier remplissage sert de pre-chargement).
            if (!started_) {
                if (FAILED(client_->Start())) return false;
                started_ = true;
            }
            if (WaitForSingleObject(stopEvent, 10) == WAIT_OBJECT_0) return false;
            continue;
        }
        UINT32 n = avail < (UINT32)frames ? avail : (UINT32)frames;
        BYTE* buf = nullptr;
        if (FAILED(render_->GetBuffer(n, &buf))) return false;
        memcpy(buf, data, n * kChannels * sizeof(int16_t));
        if (FAILED(render_->ReleaseBuffer(n, 0))) return false;
        data += n * kChannels;
        frames -= n;
    }
    return true;
}

void AudioOut::Drain(HANDLE stopEvent)
{
    if (!client_) return;
    if (!started_) {
        if (FAILED(client_->Start())) return;
        started_ = true;
    }
    // Au plus la duree du tampon, plus une marge, si le peripherique ne consomme plus rien.
    for (int i = 0; i < (int)(kBufferDuration / 100000) + 100; ++i) {
        UINT32 padding = 0;
        if ((watcher_ && watcher_->changed) || FAILED(client_->GetCurrentPadding(&padding)) || padding == 0)
            return;
        if (WaitForSingleObject(stopEvent, 10) == WAIT_OBJECT_0) return;
    }
}
