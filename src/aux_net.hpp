#pragma once
// Uscita di rete di un'aux: lo stesso contenuto dell'uscita su monitor, inviato in NDI (High
// Bandwidth) e/o OMT alla risoluzione e al frame rate del canvas di OBS.
//
// Il video viene disegnato a ogni frame di OBS in una texture, riletto dalla GPU in modo
// asincrono (due frame di ritardo, per non bloccare il rendering) e passato a un thread dedicato
// che lo invia. L'audio segue le regole di DistroAV: l'audio della sorgente se è una fonte con
// audio, il mix principale di OBS per Program, nessun audio per scene, Preview e nero.

#include <obs.h>

#include <QString>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "aux_output.hpp"

namespace Omt {
class Sender;
}

namespace AuxNet {

enum class Protocol { Ndi, Omt };

// NDI usa il runtime installato dall'utente (NDI Tools o NDI Runtime), caricato solo quando si accende
// un'uscita NDI: NdiAvailable() controlla che il file esista, senza caricarlo. OMT è compilato nel
// plugin: OmtAvailable() dice se il processore è adatto.
bool NdiAvailable();
bool OmtAvailable();
bool Available(Protocol p);
void Unload(); // alla chiusura del plugin, dopo che tutte le uscite sono state fermate

const char *NdiDownloadUrl();

} // namespace AuxNet

enum class AuxAudioMode {
	None,    // scene, Preview, nero: solo video
	Source,  // audio della sorgente (media, cattura, VLC…)
	Program, // mix principale di OBS (traccia 1)
};

class AuxNetOutput {
public:
	AuxNetOutput();
	~AuxNetOutput();
	AuxNetOutput(const AuxNetOutput &) = delete;
	AuxNetOutput &operator=(const AuxNetOutput &) = delete;

	// Tutte le funzioni seguenti vanno chiamate dal thread dell'interfaccia.

	// Nome dello stream (es. "AUX 1 - Palco"): in rete appare come "PC (AUX 1 - Palco)".
	void SetName(const QString &name);
	// Accende o spegne un protocollo. false se la libreria manca o non si carica.
	bool SetEnabled(AuxNet::Protocol p, bool on);
	bool IsEnabled(AuxNet::Protocol p) const;
	bool IsActive() const { return ndiOn || omtOn; }

	void SetSource(obs_source_t *src, AuxAudioMode audio);
	void SetScaleMode(AuxScaleMode mode);
	// Risoluzione dello stream; 0×0 = quella del canvas. Cambia al frame successivo, senza riavvio.
	void SetResolution(uint32_t cx, uint32_t cy);
	// Schermata di test (non posseduta): come AuxOutput::SetPattern.
	void SetPattern(gs_texture_t *tex);

	void Stop(); // ferma tutto, i protocolli restano segnati come spenti

	// Quale audio inviare per una sorgente scelta (non per Program)
	static AuxAudioMode AudioModeFor(obs_source_t *src);

private:
	struct VideoFrame {
		std::vector<uint8_t> data;
		uint32_t cx = 0, cy = 0, linesize = 0;
		uint64_t timestamp = 0; // ns, stesso orologio dell'audio di OBS
	};
	struct AudioPacket {
		std::vector<float> data; // planare: canale 0, poi canale 1…
		uint32_t frames = 0, channels = 0, rate = 0;
		uint64_t timestamp = 0;
	};

	void Restart(); // applica nome e protocolli: ferma e riparte
	void Start();
	void Shutdown();

	void HookAudio();
	void UnhookAudio();
	void PushAudio(const struct audio_data *audio, bool muted);

	static void RenderedCallback(void *param);
	void Render(); // thread grafico
	void FreeGraphics();

	void WorkerLoop();
	void SendVideo(const VideoFrame &f);
	void SendAudio(const AudioPacket &a);

	static void SourceAudioCallback(void *param, obs_source_t *source, const struct audio_data *audio, bool muted);
	static void MixAudioCallback(void *param, size_t mix_idx, struct audio_data *data);

	// Impostazioni (thread dell'interfaccia)
	QString name;
	bool ndiOn = false;
	bool omtOn = false;
	bool running = false;
	AuxAudioMode audioMode = AuxAudioMode::None;
	obs_source_t *audioSource = nullptr; // sorgente agganciata per l'audio (riferimento forte)
	bool audioHooked = false;
	uint64_t audioAdjust = 0, audioNext = 0; // solo il thread audio della sorgente, vedi SourceAudioCallback
	bool showing = false;                    // abbiamo chiamato obs_source_inc_showing sulla sorgente

	// Condivisi con il thread grafico (protetti da mtx)
	std::mutex mtx;
	obs_source_t *source = nullptr; // riferimento forte
	gs_texture_t *pattern = nullptr;
	AuxScaleMode scaleMode = AuxScaleMode::Fit;
	uint32_t outCx = 0, outCy = 0; // 0 = canvas

	// Thread grafico
	static constexpr int kStages = 3;
	gs_texrender_t *texrender = nullptr;
	gs_stagesurf_t *stages[kStages] = {};
	bool staged[kStages] = {};
	uint64_t stagedTs[kStages] = {};
	int stageIdx = 0;
	uint32_t stageCx = 0, stageCy = 0;
	uint64_t lastFrameTs = 0; // il callback arriva una volta per ogni canvas: un solo frame per tick

	// Invio (thread di lavoro)
	void *ndiSender = nullptr; // NDIlib_send_instance_t
	std::unique_ptr<Omt::Sender> omtSender;
	uint32_t fpsNum = 30, fpsDen = 1;
	bool colorBt601 = false;
	// Nessun ricevitore collegato: niente rendering, lettura e codifica (si controlla due volte al secondo)
	std::atomic<bool> hasReceivers{false};
	void PollReceivers();

	std::thread worker;
	std::mutex qMtx;
	std::condition_variable qCv;
	bool stopWorker = false;
	std::unique_ptr<VideoFrame> pendingVideo;
	std::vector<std::unique_ptr<VideoFrame>> pool;
	std::deque<AudioPacket> audioQueue;
};
