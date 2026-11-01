#include "player.h"
#include "audio_out.h"
#include "json_path.h"
#include "playlist.h"
#include "util.h"
#include "youtube.h"
#include <objbase.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/opt.h>
}

namespace {

std::wstring AvError(int err)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(err, buf, sizeof buf);
    return Utf8ToWide(buf);
}

// Contextes FFmpeg d'une connexion, liberes automatiquement.
struct Decoding {
    AVFormatContext* fmt = nullptr;
    AVCodecContext* dec = nullptr;
    SwrContext* swr = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    AVChannelLayout inLayout = {};
    int inRate = 0;
    int inFormat = -1;

    ~Decoding()
    {
        av_channel_layout_uninit(&inLayout);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        swr_free(&swr);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
    }

    // (Re)configure la conversion si le format des trames change (ex. AAC+ qui double la frequence).
    bool PrepareResampler(const AVFrame* f)
    {
        if (swr && f->sample_rate == inRate && f->format == inFormat &&
            av_channel_layout_compare(&f->ch_layout, &inLayout) == 0)
            return true;
        swr_free(&swr);
        AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        if (swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, AudioOut::kRate, &f->ch_layout,
                                (AVSampleFormat)f->format, f->sample_rate, 0, nullptr) < 0 ||
            swr_init(swr) < 0)
            return false;
        av_channel_layout_uninit(&inLayout);
        av_channel_layout_copy(&inLayout, &f->ch_layout);
        inRate = f->sample_rate;
        inFormat = f->format;
        return true;
    }
};

// Titre ICY (Icecast/Shoutcast) : StreamTitle='Artiste - Titre';
std::string IcyTitle(AVFormatContext* fmt)
{
    uint8_t* packet = nullptr;
    std::string title;
    if (av_opt_get(fmt, "icy_metadata_packet", AV_OPT_SEARCH_CHILDREN, &packet) >= 0 && packet) {
        const char* s = strstr((const char*)packet, "StreamTitle='");
        if (s) {
            s += 13;
            const char* e = strstr(s, "';");
            title.assign(s, e ? (size_t)(e - s) : strlen(s));
        }
    }
    av_free(packet);
    return title;
}

// Titre dans les metadonnees (commentaires Ogg, ID3 du HLS...).
std::string DictTitle(const AVDictionary* d)
{
    const AVDictionaryEntry* t = av_dict_get(d, "title", nullptr, 0);
    if (!t || !*t->value) return {};
    const AVDictionaryEntry* a = av_dict_get(d, "artist", nullptr, 0);
    if (a && *a->value) return std::string(a->value) + " - " + t->value;
    return t->value;
}

std::string CurrentTitle(AVFormatContext* fmt, AVStream* st)
{
    std::string t = IcyTitle(fmt);
    if (t.empty()) t = DictTitle(st->metadata);
    if (t.empty()) t = DictTitle(fmt->metadata);
    return t;
}

// Titre dans la reponse de l'API. Plusieurs chemins separes par | sont joints par " - "
// (ex. "song.artist|song.title" donne "Artiste - Titre").
std::string JsonTitle(const std::string& body, const std::string& fields)
{
    std::string title;
    size_t pos = 0;
    while (pos <= fields.size()) {
        size_t bar = fields.find('|', pos);
        if (bar == std::string::npos) bar = fields.size();
        std::string value;
        if (JsonGet(body, fields.substr(pos, bar - pos), value) && !value.empty()) {
            if (!title.empty()) title += " - ";
            title += value;
        }
        pos = bar + 1;
    }
    return title;
}

}  // namespace

// Une lecture (une session), partagee entre Player et ses threads, et liberee par le
// dernier qui la lache : Player::Stop n'a donc pas besoin d'attendre les threads.
struct Player::Job {
    HWND notify = nullptr;
    UINT msg = 0;
    unsigned session = 0;
    std::string url;
    float volume = 1.0f;   // gain applique au son, garde par AudioOut d'une connexion a l'autre
    std::string metaUrl;
    std::string metaField;
    bool youtube = false;  // lien YouTube, lu grace a yt-dlp
    bool ended = false;    // video arrivee a la fin : on s'arrete au lieu de se reconnecter
    std::string ytTitle;   // titre de la video deja envoye
    // Titre du flux deja envoye : garde d'une connexion a l'autre, pour ne pas renvoyer
    // (et redater dans l'historique) le meme titre apres une reconnexion.
    std::string streamTitle;
    HANDLE stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE threads[2] = {};
    DWORD threadCount = 0;
    std::atomic<bool> stop{false};
    std::atomic<int> refs{1};

    ~Job()
    {
        for (DWORD i = 0; i < threadCount; ++i) CloseHandle(threads[i]);
        CloseHandle(stopEvent);
    }
    void Release()
    {
        if (--refs == 0) delete this;
    }

    void Spawn(LPTHREAD_START_ROUTINE fn)
    {
        ++refs;  // rendue par le thread a la fin
        HANDLE h = CreateThread(nullptr, 0, fn, this, 0, nullptr);
        if (h) threads[threadCount++] = h;
        else Release();
    }
    static DWORD WINAPI PlayThread(void* self)
    {
        static_cast<Job*>(self)->Run();
        static_cast<Job*>(self)->Release();
        return 0;
    }
    static DWORD WINAPI MetaThread(void* self)
    {
        static_cast<Job*>(self)->RunMetadata();
        static_cast<Job*>(self)->Release();
        return 0;
    }
    static int Interrupt(void* self) { return static_cast<Job*>(self)->stop ? 1 : 0; }

    void Run();
    void RunMetadata();
    bool PlayOnce(AudioOut& out, std::wstring& error);
    void Post(PlayerEventType type, const std::wstring& text = std::wstring());
};

void Player::Start(HWND notify, UINT msg, const std::string& url, float volume,
                   const std::string& metaUrl, const std::string& metaField)
{
    static bool networkReady = false;
    if (!networkReady) {
        av_log_set_level(AV_LOG_QUIET);
        avformat_network_init();
        networkReady = true;
    }
    Stop();
    job_ = new Job;
    job_->notify = notify;
    job_->msg = msg;
    job_->session = ++session_;
    job_->url = url;
    job_->volume = volume;
    job_->metaUrl = metaUrl;
    job_->metaField = metaField;
    job_->youtube = IsYouTubeUrl(Utf8ToWide(url));
    if (!job_->stopEvent) {  // sans lui, les attentes ne dureraient pas : pas de thread
        job_->Post(PlayerEventType::Error, L"ressources Windows insuffisantes");
        return;
    }
    job_->Spawn(Job::PlayThread);
    if (!metaUrl.empty() && !metaField.empty()) job_->Spawn(Job::MetaThread);
}

void Player::Stop(DWORD wait)
{
    if (!job_) return;
    job_->stop = true;
    SetEvent(job_->stopEvent);
    if (wait && job_->threadCount) WaitForMultipleObjects(job_->threadCount, job_->threads, TRUE, wait);
    job_->Release();
    job_ = nullptr;
}

// Interroge l'API de titres. Respecte "delayToRefresh" (ms) s'il est fourni (API Radio France).
void Player::Job::RunMetadata()
{
    std::string last;
    while (!stop) {
        DWORD delay = 30000;
        std::string body, title, refresh;
        if (ReadUrlText(metaUrl, Interrupt, this, body)) {
            delay = 15000;
            title = JsonTitle(body, metaField);
            if (!title.empty() && title != last) {
                last = title;
                Post(PlayerEventType::Title, Utf8ToWide(title));
            }
            if (JsonGet(body, "delayToRefresh", refresh)) {
                long ms = atol(refresh.c_str());
                delay = ms < 5000 ? 5000 : ms > 60000 ? 60000 : (DWORD)ms;
            }
        }
        if (WaitForSingleObject(stopEvent, delay) == WAIT_OBJECT_0) break;
    }
}

void Player::Job::Post(PlayerEventType type, const std::wstring& text)
{
    PlayerEvent* ev = new PlayerEvent{session, type, text};
    if (!PostMessageW(notify, msg, 0, (LPARAM)ev)) delete ev;
}

void Player::Job::Run()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        static const DWORD kRetryDelays[] = {2000, 5000, 10000};
        AudioOut out;  // doit etre detruite avant CoUninitialize
        int failures = 0;
        while (!stop) {
            Post(PlayerEventType::Connecting);
            std::wstring error;
            if (PlayOnce(out, error)) failures = 0;
            out.Close();
            if (stop) break;
            if (ended) {
                Post(PlayerEventType::Ended);
                break;
            }
            Post(PlayerEventType::Error, error);
            DWORD delay = kRetryDelays[failures < 2 ? failures : 2];
            ++failures;
            if (WaitForSingleObject(stopEvent, delay) == WAIT_OBJECT_0) break;
        }
    }
    CoUninitialize();
}

// Une connexion complete. Renvoie vrai si de l'audio a ete joue.
bool Player::Job::PlayOnce(AudioOut& out, std::wstring& error)
{
    std::string streamUrl;
    if (youtube) {
        // L'adresse du flux expire : on la redemande a chaque connexion.
        std::string title;
        if (!ResolveYouTube(url, stopEvent, streamUrl, title, error)) return false;
        if (!title.empty() && title != ytTitle) {
            ytTitle = title;
            Post(PlayerEventType::Title, Utf8ToWide(title));
        }
    } else {
        streamUrl = ResolvePlaylist(url, Interrupt, this);
    }
    if (stop) return false;

    Decoding d;
    d.fmt = avformat_alloc_context();
    if (!d.fmt) {
        error = L"memoire insuffisante";
        return false;
    }
    d.fmt->interrupt_callback.callback = Interrupt;
    d.fmt->interrupt_callback.opaque = this;
    AVDictionary* opts = nullptr;
    av_dict_set(&opts, "icy", "1", 0);
    av_dict_set(&opts, "rw_timeout", "15000000", 0);  // 15 s sans donnees = coupure
    av_dict_set(&opts, "user_agent", "MicroRadio/1.0", 0);
    if (youtube) {
        // Une video se reprend la ou elle en etait apres une micro-coupure (requete partielle).
        av_dict_set(&opts, "reconnect", "1", 0);
        av_dict_set(&opts, "reconnect_on_network_error", "1", 0);
        av_dict_set(&opts, "reconnect_delay_max", "10", 0);
    }
    int r = avformat_open_input(&d.fmt, streamUrl.c_str(), nullptr, &opts);
    av_dict_free(&opts);
    if (r < 0) {
        error = L"connexion impossible (" + AvError(r) + L")";
        return false;
    }
    if ((r = avformat_find_stream_info(d.fmt, nullptr)) < 0) {
        error = L"flux illisible (" + AvError(r) + L")";
        return false;
    }
    int si = av_find_best_stream(d.fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (si < 0) {
        error = L"aucune piste audio dans le flux";
        return false;
    }
    AVStream* st = d.fmt->streams[si];
    const AVCodec* codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) {
        error = L"format audio non pris en charge (" + Utf8ToWide(avcodec_get_name(st->codecpar->codec_id)) + L")";
        return false;
    }
    d.dec = avcodec_alloc_context3(codec);
    r = d.dec ? avcodec_parameters_to_context(d.dec, st->codecpar) : AVERROR(ENOMEM);
    if (r >= 0) r = avcodec_open2(d.dec, codec, nullptr);
    if (r < 0) {
        error = L"decodeur indisponible (" + AvError(r) + L")";
        return false;
    }

    const AVDictionaryEntry* name = av_dict_get(d.fmt->metadata, "icy-name", nullptr, 0);
    if (name && *name->value) Post(PlayerEventType::StationName, Utf8ToWide(name->value));

    if (stop) return false;  // pas de sortie audio pour une lecture deja arretee
    if (!out.Open(volume)) {
        error = L"aucune sortie audio disponible";
        return false;
    }
    volume = -1.0f;  // AudioOut garde ce gain, meme apres un changement de sortie

    d.pkt = av_packet_alloc();
    d.frame = av_frame_alloc();
    if (!d.pkt || !d.frame) {
        error = L"memoire insuffisante";
        return false;
    }
    std::vector<int16_t> pcm;
    bool played = false;     // de l'audio a ete envoye a la sortie
    bool announced = false;  // Playing envoye : le son s'entend (tampon plein, lecture demarree)
    int badFrames = 0;       // trames de suite que le resampler n'a pas pu convertir
    const int kMaxBadFrames = 50;
    ULONGLONG nextTitleCheck = 0;

    auto announce = [&]() {
        if (!announced && out.Started()) {
            announced = true;
            Post(PlayerEventType::Playing);
        }
    };
    // Envoie a la sortie les trames converties ; rouvre la nouvelle sortie par defaut si
    // elle a change. Faux si plus aucune sortie n'est disponible.
    auto play = [&](int n) {
        if (out.Write(pcm.data(), n, stopEvent)) {
            played = true;
            announce();
            return true;
        }
        if (stop || out.Open(-1.0f)) return true;
        error = L"sortie audio perdue";
        return false;
    };
    // Convertit la trame (ou, si elle est nulle, ce qui reste dans le resampler), puis joue.
    auto convert = [&](const AVFrame* frame) {
        int in = frame ? frame->nb_samples : 0;
        int max = swr_get_out_samples(d.swr, in);
        if (max <= 0) return true;
        pcm.resize((size_t)max * AudioOut::kChannels);
        uint8_t* dst = (uint8_t*)pcm.data();
        int n = swr_convert(d.swr, &dst, max, frame ? (const uint8_t**)frame->extended_data : nullptr, in);
        return n <= 0 || play(n);
    };
    // Joue les trames pretes dans le decodeur. Faux si la sortie est perdue, ou si les
    // trames ne peuvent plus etre converties (on reconnecte au lieu de rester muet).
    auto decode = [&]() {
        while (!stop && avcodec_receive_frame(d.dec, d.frame) >= 0) {
            if (!d.PrepareResampler(d.frame)) {
                if (++badFrames < kMaxBadFrames) continue;
                error = L"conversion audio impossible";
                return false;
            }
            badFrames = 0;
            if (!convert(d.frame)) return false;
        }
        return true;
    };

    while (!stop) {
        r = av_read_frame(d.fmt, d.pkt);
        if (r < 0) {
            error = r == AVERROR_EOF ? std::wstring(L"le flux s'est arrete") : L"connexion perdue (" + AvError(r) + L")";
            if (r == AVERROR_EOF) {
                ended = youtube;
                // Fin du flux : on joue la fin gardee par le decodeur, le resampler et le tampon audio.
                if (avcodec_send_packet(d.dec, nullptr) >= 0 && decode() && d.swr && convert(nullptr) && !stop) {
                    out.Play();
                    announce();  // flux plus court que le tampon : la lecture ne demarre qu'ici
                    out.Drain(stopEvent);
                }
            }
            break;
        }
        // Titre du flux : une fois par seconde suffit (lu a chaque paquet, il serait copie
        // une quarantaine de fois par seconde).
        ULONGLONG now = GetTickCount64();
        if (metaUrl.empty() && !youtube && now >= nextTitleCheck) {
            nextTitleCheck = now + 1000;
            std::string title = CurrentTitle(d.fmt, st);
            if (!title.empty() && title != streamTitle) {
                streamTitle = title;
                Post(PlayerEventType::Title, Utf8ToWide(title));
            }
        }
        bool ok = d.pkt->stream_index != si || avcodec_send_packet(d.dec, d.pkt) < 0 || decode();
        av_packet_unref(d.pkt);
        if (!ok) return played;
    }
    return played;
}
