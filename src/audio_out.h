#pragma once
#include <windows.h>
#include <stdint.h>

struct IAudioClient;
struct IAudioRenderClient;
struct ISimpleAudioVolume;
struct IMMDeviceEnumerator;
class DeviceWatcher;

// Sortie audio WASAPI (mode partage). Recoit toujours du PCM 16 bits stereo 48 kHz,
// Windows convertit vers le format du peripherique.
// Suit le peripherique par defaut : s'il change, Write echoue et l'appelant rouvre.
// A detruire avant CoUninitialize.
class AudioOut {
public:
    static const int kRate = 48000;
    static const int kChannels = 2;

    ~AudioOut();
    // volume de 0 a 1, ou negatif pour garder le niveau qu'avait la sortie a sa
    // fermeture (reglage du melangeur de Windows compris).
    bool Open(float volume);
    void Close();
    // Bloque tant que le tampon est plein. Faux si le peripherique a disparu ou change,
    // ou si stopEvent est signale.
    bool Write(const int16_t* data, int frames, HANDLE stopEvent);

private:
    IMMDeviceEnumerator* enumerator_ = nullptr;
    DeviceWatcher* watcher_ = nullptr;
    IAudioClient* client_ = nullptr;
    IAudioRenderClient* render_ = nullptr;
    ISimpleAudioVolume* volume_ = nullptr;
    float level_ = -1.0f;  // dernier volume connu, negatif = jamais regle
    unsigned bufferFrames_ = 0;
    bool started_ = false;
};
