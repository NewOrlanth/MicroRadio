#pragma once
#include <windows.h>
#include <stdint.h>

struct IAudioClient;
struct IAudioRenderClient;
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
    // gain de 0 a 1 applique aux echantillons, ou negatif pour garder le precedent.
    // Le volume de la session audio de Windows n'est jamais modifie : Windows
    // l'enregistrerait dans le registre.
    bool Open(float gain);
    void Close();
    // Bloque tant que le tampon est plein. Faux si le peripherique a disparu ou change,
    // ou si stopEvent est signale.
    bool Write(const int16_t* data, int frames, HANDLE stopEvent);
    // Demarre la lecture sans attendre que le tampon soit plein (fin du flux).
    void Play();
    // Fin du flux : joue ce qui reste dans le tampon (demarre la lecture si besoin) avant la
    // fermeture. S'arrete aussi si stopEvent est signale ou si la sortie change.
    void Drain(HANDLE stopEvent);
    // Vrai une fois la lecture demarree (le son s'entend), faux pendant le pre-chargement.
    bool Started() const { return started_; }

private:
    IMMDeviceEnumerator* enumerator_ = nullptr;
    DeviceWatcher* watcher_ = nullptr;
    IAudioClient* client_ = nullptr;
    IAudioRenderClient* render_ = nullptr;
    float gain_ = 1.0f;
    unsigned bufferFrames_ = 0;
    bool started_ = false;
};
