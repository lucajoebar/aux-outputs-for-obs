#include "aux_net.hpp"
#include "aux_pattern.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <media-io/audio-io.h>
#include <util/bmem.h>
#include <util/platform.h>

#include "ndi/Processing.NDI.Lib.h"
#define OMT_NO_AUTOLINK // la libreria si carica a runtime (Omt())
#include "omt/libomt.h"

#include <QByteArray>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

// ---------------------------------------------------------------- librerie

namespace {

#ifdef _WIN32
using LibHandle = HMODULE;
#else
using LibHandle = void *;
#endif

LibHandle LoadLib(const std::string &path)
{
#ifdef _WIN32
	wchar_t *w = nullptr;
	if (!os_utf8_to_wcs_ptr(path.c_str(), 0, &w) || !w)
		return nullptr;
	// La ricerca delle dipendenze parte dalla cartella della libreria stessa
	HMODULE h = LoadLibraryExW(w, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	bfree(w);
	return h;
#else
	return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void *Sym(LibHandle h, const char *name)
{
#ifdef _WIN32
	return reinterpret_cast<void *>(GetProcAddress(h, name));
#else
	return dlsym(h, name);
#endif
}

void FreeLib(LibHandle h)
{
	if (!h)
		return;
#ifdef _WIN32
	FreeLibrary(h);
#else
	dlclose(h);
#endif
}

std::string EnvDir(const char *var)
{
	const char *v = getenv(var);
	return v ? std::string(v) : std::string();
}

// Cartella in cui si trova il binario del plugin (su macOS: Contents/MacOS del bundle)
std::string ModuleDir()
{
	const char *bin = obs_get_module_binary_path(obs_current_module());
	if (!bin)
		return std::string();
	std::string p(bin);
	size_t sep = p.find_last_of("/\\");
	return sep == std::string::npos ? std::string() : p.substr(0, sep);
}

// NDI: un nuovo tentativo di caricamento al massimo ogni pochi secondi (le richieste remote
// leggono la disponibilità spesso)
constexpr uint64_t kRetryNs = 3000000000ULL;

// ---- NDI

LibHandle g_ndiLib = nullptr;
const NDIlib_v6 *g_ndi = nullptr;
uint64_t g_ndiLastTry = 0;
bool g_ndiTried = false;

const NDIlib_v6 *Ndi()
{
	if (g_ndi)
		return g_ndi;
	uint64_t now = os_gettime_ns();
	if (g_ndiTried && now - g_ndiLastTry < kRetryNs)
		return nullptr;
	g_ndiTried = true;
	g_ndiLastTry = now;

	std::vector<std::string> candidates;
#ifdef _WIN32
	for (const char *var : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) {
		std::string d = EnvDir(var);
		if (!d.empty())
			candidates.push_back(d + "\\" NDILIB_LIBRARY_NAME);
	}
	candidates.push_back(NDILIB_LIBRARY_NAME); // nel percorso di sistema
#elif defined(__APPLE__)
	for (const char *var : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) {
		std::string d = EnvDir(var);
		if (!d.empty())
			candidates.push_back(d + "/libndi.dylib");
	}
	candidates.push_back("/usr/local/lib/libndi.dylib");
	candidates.push_back("/Library/NDI SDK for Apple/lib/macOS/libndi.dylib");
#else
	candidates.push_back("libndi.so.6");
	candidates.push_back("libndi.so.5");
#endif

	for (const std::string &path : candidates) {
		LibHandle h = LoadLib(path);
		if (!h)
			continue;
		using LoadFn = const NDIlib_v6 *(*)(void);
		auto load = reinterpret_cast<LoadFn>(Sym(h, "NDIlib_v6_load"));
		const NDIlib_v6 *api = load ? load() : nullptr;
		if (api && api->initialize && api->initialize()) {
			g_ndiLib = h;
			g_ndi = api;
			const char *ver = api->version ? api->version() : "?";
			obs_log(LOG_INFO, "runtime NDI caricato: %s (%s)", path.c_str(), ver);
			return g_ndi;
		}
		obs_log(LOG_WARNING, "runtime NDI trovato ma non inizializzato: %s", path.c_str());
		FreeLib(h);
	}
	obs_log(LOG_INFO, "runtime NDI non trovato: le uscite NDI non sono disponibili");
	return nullptr;
}

// ---- OMT (libomt + codec libvmx, installati accanto al plugin)
//
// Si caricano solo quando si accende un'uscita OMT: libomt contiene un runtime .NET e non si può più
// scaricare, e nel processo di OBS può esserci già quello del plugin OMT ufficiale (omtplugin).

struct OmtApi {
	omt_send_t *(*send_create)(const char *, OMTQuality) = nullptr;
	void (*send_destroy)(omt_send_t *) = nullptr;
	int (*send)(omt_send_t *, OMTMediaFrame *) = nullptr;
	int (*send_connections)(omt_send_t *) = nullptr; // facoltativa
};

LibHandle g_vmxLib = nullptr;
LibHandle g_omtLib = nullptr;
OmtApi g_omt;
bool g_omtOk = false;

struct OmtFiles {
	std::string dir, vmx, omt;
};

OmtFiles OmtPaths()
{
	OmtFiles f;
	f.dir = ModuleDir();
	if (f.dir.empty())
		return f;
#ifdef _WIN32
	f.vmx = f.dir + "\\libvmx.dll";
	f.omt = f.dir + "\\libomt.dll";
#elif defined(__APPLE__)
	f.vmx = f.dir + "/libvmx.dylib";
	f.omt = f.dir + "/libomt.dylib";
#else
	f.vmx = f.dir + "/libvmx.so";
	f.omt = f.dir + "/libomt.so";
#endif
	return f;
}

// Solo un controllo sui file: non carica niente
bool OmtInstalled()
{
	const OmtFiles f = OmtPaths();
	return !f.dir.empty() && os_file_exists(f.vmx.c_str()) && os_file_exists(f.omt.c_str());
}

const OmtApi *Omt()
{
	if (g_omtOk)
		return &g_omt;
	const OmtFiles files = OmtPaths();
	if (files.dir.empty())
		return nullptr;
	// libomt cerca il codec per nome: caricandolo prima dal percorso completo, il sistema lo
	// trova già in memoria anche se la cartella del plugin non è nel percorso di ricerca.
	if (!g_vmxLib)
		g_vmxLib = LoadLib(files.vmx);
	if (!g_omtLib)
		g_omtLib = LoadLib(files.omt);
	if (!g_vmxLib || !g_omtLib) {
		obs_log(LOG_WARNING, "librerie OMT non caricate da %s", files.dir.c_str());
		return nullptr;
	}
	g_omt.send_create = reinterpret_cast<decltype(g_omt.send_create)>(Sym(g_omtLib, "omt_send_create"));
	g_omt.send_destroy = reinterpret_cast<decltype(g_omt.send_destroy)>(Sym(g_omtLib, "omt_send_destroy"));
	g_omt.send = reinterpret_cast<decltype(g_omt.send)>(Sym(g_omtLib, "omt_send"));
	g_omt.send_connections =
		reinterpret_cast<decltype(g_omt.send_connections)>(Sym(g_omtLib, "omt_send_connections"));
	if (!g_omt.send_create || !g_omt.send_destroy || !g_omt.send) {
		obs_log(LOG_WARNING, "libomt senza le funzioni attese");
		return nullptr;
	}
	g_omtOk = true;
	obs_log(LOG_INFO, "librerie OMT caricate da %s", files.dir.c_str());
	return &g_omt;
}

// NDI e OMT non accettano alcuni caratteri nei nomi delle sorgenti
std::string StreamName(const QString &name)
{
	QString n = name;
	for (QChar c : QStringLiteral("\\/:*?\"<>|()[]"))
		n.replace(c, QLatin1Char(' '));
	n = n.simplified();
	if (n.isEmpty())
		n = QStringLiteral("AUX");
	return n.toUtf8().toStdString();
}

} // namespace

namespace AuxNet {

bool NdiAvailable()
{
	return Ndi() != nullptr;
}

bool OmtAvailable()
{
	return OmtInstalled();
}

bool Available(Protocol p)
{
	return p == Protocol::Ndi ? NdiAvailable() : OmtAvailable();
}

void Unload()
{
	if (g_ndi) {
		g_ndi->destroy();
		g_ndi = nullptr;
	}
	FreeLib(g_ndiLib);
	g_ndiLib = nullptr;
	// libomt (runtime .NET compilato) resta caricata fino alla chiusura del processo
}

const char *NdiDownloadUrl()
{
	return "https://ndi.video/tools/";
}

} // namespace AuxNet

// ---------------------------------------------------------------- AuxNetOutput

AuxNetOutput::AuxNetOutput() {}

AuxNetOutput::~AuxNetOutput()
{
	Stop();
	SetSource(nullptr, AuxAudioMode::None);
}

AuxAudioMode AuxNetOutput::AudioModeFor(obs_source_t *src)
{
	if (!src)
		return AuxAudioMode::None;
	// Come DistroAV: le scene non hanno un mix audio proprio fuori da Program
	if (obs_scene_from_source(src) || obs_group_from_source(src))
		return AuxAudioMode::None;
	return (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) ? AuxAudioMode::Source : AuxAudioMode::None;
}

void AuxNetOutput::SetName(const QString &n)
{
	if (n == name)
		return;
	name = n;
	if (running)
		Restart();
}

bool AuxNetOutput::SetEnabled(AuxNet::Protocol p, bool on)
{
	if (on && !AuxNet::Available(p))
		return false;
	// I file ci sono, ma vanno anche caricati: succede solo qui, quando si accende un'uscita OMT
	if (on && p == AuxNet::Protocol::Omt && !Omt())
		return false;
	bool &flag = (p == AuxNet::Protocol::Ndi) ? ndiOn : omtOn;
	if (flag == on)
		return true;
	flag = on;
	Restart();
	return true;
}

bool AuxNetOutput::IsEnabled(AuxNet::Protocol p) const
{
	return p == AuxNet::Protocol::Ndi ? ndiOn : omtOn;
}

void AuxNetOutput::Stop()
{
	ndiOn = omtOn = false;
	Shutdown();
}

void AuxNetOutput::Restart()
{
	Shutdown();
	if (ndiOn || omtOn)
		Start();
}

void AuxNetOutput::SetSource(obs_source_t *src, AuxAudioMode audio)
{
	obs_source_t *ref = src ? obs_source_get_ref(src) : nullptr;
	if (running && ref)
		obs_source_inc_showing(ref); // le fonti multimediali vanno avanti anche se l'aux è spenta

	if (running)
		UnhookAudio();

	obs_source_t *old = nullptr;
	{
		std::lock_guard<std::mutex> lock(mtx);
		old = source;
		source = ref;
	}
	if (old) {
		if (running && showing)
			obs_source_dec_showing(old);
		obs_source_release(old);
	}
	showing = running && ref;
	audioMode = audio;
	if (running)
		HookAudio();
}

void AuxNetOutput::SetScaleMode(AuxScaleMode mode)
{
	std::lock_guard<std::mutex> lock(mtx);
	scaleMode = mode;
}

void AuxNetOutput::SetResolution(uint32_t cx, uint32_t cy)
{
	std::lock_guard<std::mutex> lock(mtx);
	outCx = cx;
	outCy = cy;
}

void AuxNetOutput::SetPattern(gs_texture_t *tex)
{
	std::lock_guard<std::mutex> lock(mtx);
	pattern = tex;
}

void AuxNetOutput::Start()
{
	if (running)
		return;
	const std::string n = StreamName(name);

	obs_video_info ovi = {};
	if (obs_get_video_info(&ovi)) {
		fpsNum = std::max(ovi.fps_num, 1u);
		fpsDen = std::max(ovi.fps_den, 1u);
		colorBt601 = ovi.colorspace == VIDEO_CS_601;
	}

	if (ndiOn) {
		if (const NDIlib_v6 *ndi = Ndi()) {
			NDIlib_send_create_t create;
			create.p_ndi_name = n.c_str();
			create.p_groups = nullptr;
			// Il ritmo lo dà già il rendering di OBS: niente orologio interno di NDI
			create.clock_video = false;
			create.clock_audio = false;
			ndiSender = ndi->send_create(&create);
		}
		if (!ndiSender)
			obs_log(LOG_WARNING, "impossibile creare l'uscita NDI \"%s\"", n.c_str());
	}
	if (omtOn) {
		if (const OmtApi *omt = Omt())
			omtSender = omt->send_create(n.c_str(), OMTQuality_Default);
		if (!omtSender)
			obs_log(LOG_WARNING, "impossibile creare l'uscita OMT \"%s\"", n.c_str());
	}
	if (!ndiSender && !omtSender)
		return;

	stopWorker = false;
	hasReceivers = false;
	worker = std::thread(&AuxNetOutput::WorkerLoop, this);
	running = true;

	{
		std::lock_guard<std::mutex> lock(mtx);
		if (source) {
			obs_source_inc_showing(source);
			showing = true;
		}
	}
	HookAudio();
	obs_add_main_rendered_callback(RenderedCallback, this);
	obs_log(LOG_INFO, "uscita di rete \"%s\" avviata (%s%s%s)", n.c_str(), ndiSender ? "NDI" : "",
		ndiSender && omtSender ? " + " : "", omtSender ? "OMT" : "");
}

void AuxNetOutput::Shutdown()
{
	if (!running)
		return;
	// Da qui il thread grafico non chiama più Render
	obs_remove_main_rendered_callback(RenderedCallback, this);
	UnhookAudio();

	{
		std::lock_guard<std::mutex> lock(qMtx);
		stopWorker = true;
	}
	qCv.notify_all();
	if (worker.joinable())
		worker.join();
	{
		std::lock_guard<std::mutex> lock(qMtx);
		pendingVideo.reset();
		audioQueue.clear();
		pool.clear();
	}

	if (ndiSender) {
		if (g_ndi)
			g_ndi->send_destroy(static_cast<NDIlib_send_instance_t>(ndiSender));
		ndiSender = nullptr;
	}
	if (omtSender) {
		if (g_omtOk)
			g_omt.send_destroy(static_cast<omt_send_t *>(omtSender));
		omtSender = nullptr;
	}

	FreeGraphics();

	{
		std::lock_guard<std::mutex> lock(mtx);
		if (source && showing)
			obs_source_dec_showing(source);
	}
	showing = false;
	running = false;
	obs_log(LOG_INFO, "uscita di rete \"%s\" fermata", StreamName(name).c_str());
}

// ---- audio

void AuxNetOutput::HookAudio()
{
	if (audioHooked)
		return;
	if (audioMode == AuxAudioMode::Program) {
		audio_t *a = obs_get_audio();
		if (a && audio_output_connect(a, 0, nullptr, MixAudioCallback, this))
			audioHooked = true;
	} else if (audioMode == AuxAudioMode::Source) {
		obs_source_t *s = nullptr;
		{
			std::lock_guard<std::mutex> lock(mtx);
			s = source ? obs_source_get_ref(source) : nullptr;
		}
		if (s) {
			audioSource = s;
			obs_source_add_audio_capture_callback(s, SourceAudioCallback, this);
			audioHooked = true;
		}
	}
}

void AuxNetOutput::UnhookAudio()
{
	if (!audioHooked)
		return;
	if (audioSource) {
		obs_source_remove_audio_capture_callback(audioSource, SourceAudioCallback, this);
		obs_source_release(audioSource);
		audioSource = nullptr;
	} else if (audio_t *a = obs_get_audio()) {
		audio_output_disconnect(a, 0, MixAudioCallback, this);
	}
	audioHooked = false;
}

void AuxNetOutput::SourceAudioCallback(void *param, obs_source_t *, const struct audio_data *audio, bool muted)
{
	static_cast<AuxNetOutput *>(param)->PushAudio(audio, muted);
}

void AuxNetOutput::MixAudioCallback(void *param, size_t, struct audio_data *data)
{
	static_cast<AuxNetOutput *>(param)->PushAudio(data, false);
}

// Thread audio di OBS: copia e accoda, l'invio lo fa il thread di lavoro
void AuxNetOutput::PushAudio(const struct audio_data *audio, bool muted)
{
	if (!audio || !audio->frames || !hasReceivers)
		return;
	audio_t *out = obs_get_audio();
	if (!out)
		return;
	AudioPacket p;
	p.channels = (uint32_t)std::min<size_t>(audio_output_get_channels(out), MAX_AV_PLANES);
	p.rate = audio_output_get_sample_rate(out);
	p.frames = audio->frames;
	p.timestamp = audio->timestamp;
	p.data.assign((size_t)p.frames * p.channels, 0.0f);
	if (!muted)
		for (uint32_t ch = 0; ch < p.channels; ch++)
			if (audio->data[ch])
				memcpy(p.data.data() + (size_t)ch * p.frames, audio->data[ch],
				       (size_t)p.frames * sizeof(float));
	{
		std::lock_guard<std::mutex> lock(qMtx);
		if (stopWorker)
			return;
		audioQueue.push_back(std::move(p));
		while (audioQueue.size() > 100) // il thread di lavoro è fermo: non accumulare
			audioQueue.pop_front();
	}
	qCv.notify_one();
}

// ---- video (thread grafico)

void AuxNetOutput::RenderedCallback(void *param)
{
	static_cast<AuxNetOutput *>(param)->Render();
}

void AuxNetOutput::Render()
{
	obs_video_info ovi = {};
	if (!obs_get_video_info(&ovi) || !ovi.base_width || !ovi.base_height)
		return;
	uint32_t cx = ovi.base_width, cy = ovi.base_height;
	{
		std::lock_guard<std::mutex> lock(mtx);
		if (outCx && outCy) {
			cx = outCx;
			cy = outCy;
		}
	}
	const uint64_t ts = obs_get_video_frame_time();
	if (ts == lastFrameTs)
		return;
	lastFrameTs = ts;
	if (!hasReceivers) {
		// Nessuno guarda: le copie in attesa sono vecchie, quando arriva un ricevitore si riparte da capo
		for (int i = 0; i < kStages; i++)
			staged[i] = false;
		return;
	}

	if (stageCx != cx || stageCy != cy) {
		for (int i = 0; i < kStages; i++) {
			gs_stagesurface_destroy(stages[i]);
			stages[i] = nullptr;
			staged[i] = false;
		}
		stageCx = cx;
		stageCy = cy;
	}
	if (!texrender)
		texrender = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	for (int i = 0; i < kStages; i++)
		if (!stages[i])
			stages[i] = gs_stagesurface_create(cx, cy, GS_BGRA);
	if (!texrender || !stages[stageIdx])
		return;

	gs_texrender_reset(texrender);
	if (!gs_texrender_begin(texrender, cx, cy))
		return;
	vec4 black;
	vec4_set(&black, 0.0f, 0.0f, 0.0f, 1.0f);
	gs_clear(GS_CLEAR_COLOR, &black, 0.0f, 0);
	gs_ortho(0.0f, (float)cx, 0.0f, (float)cy, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_reset_blend_state();
	{
		std::lock_guard<std::mutex> lock(mtx);
		if (pattern)
			AuxRenderTexture(pattern, cx, cy);
		else if (source)
			AuxRenderSource(source, scaleMode, cx, cy);
	}
	gs_blend_state_pop();
	gs_texrender_end(texrender);

	// Copia in una superficie di lettura; si legge quella di due frame fa, già pronta,
	// così la GPU non deve fermarsi ad aspettare.
	gs_stage_texture(stages[stageIdx], gs_texrender_get_texture(texrender));
	staged[stageIdx] = true;
	stagedTs[stageIdx] = ts;
	const int readIdx = (stageIdx + 1) % kStages;
	stageIdx = readIdx;

	if (!staged[readIdx])
		return;
	staged[readIdx] = false;

	uint8_t *data = nullptr;
	uint32_t linesize = 0;
	if (!gs_stagesurface_map(stages[readIdx], &data, &linesize))
		return;

	std::unique_ptr<VideoFrame> f;
	{
		std::lock_guard<std::mutex> lock(qMtx);
		if (!pool.empty()) {
			f = std::move(pool.back());
			pool.pop_back();
		}
	}
	if (!f)
		f = std::make_unique<VideoFrame>();
	f->cx = cx;
	f->cy = cy;
	f->linesize = linesize;
	f->timestamp = stagedTs[readIdx];
	f->data.resize((size_t)linesize * cy);
	memcpy(f->data.data(), data, (size_t)linesize * cy);
	gs_stagesurface_unmap(stages[readIdx]);

	{
		std::lock_guard<std::mutex> lock(qMtx);
		// Se l'invio è in ritardo si salta il frame vecchio invece di accumulare latenza
		if (pendingVideo)
			pool.push_back(std::move(pendingVideo));
		pendingVideo = std::move(f);
	}
	qCv.notify_one();
}

void AuxNetOutput::FreeGraphics()
{
	obs_enter_graphics();
	gs_texrender_destroy(texrender);
	texrender = nullptr;
	for (int i = 0; i < kStages; i++) {
		gs_stagesurface_destroy(stages[i]);
		stages[i] = nullptr;
		staged[i] = false;
	}
	obs_leave_graphics();
	stageCx = stageCy = 0;
	stageIdx = 0;
	lastFrameTs = 0;
}

// ---- invio (thread di lavoro)

void AuxNetOutput::PollReceivers()
{
	int n = 0;
	if (ndiSender && g_ndi)
		n += std::max(g_ndi->send_get_no_connections(static_cast<NDIlib_send_instance_t>(ndiSender), 0), 0);
	if (omtSender && g_omtOk) {
		if (g_omt.send_connections)
			n += std::max(g_omt.send_connections(static_cast<omt_send_t *>(omtSender)), 0);
		else
			n += 1; // libreria senza conteggio: si invia sempre
	}
	hasReceivers = n > 0;
}

void AuxNetOutput::WorkerLoop()
{
	uint64_t nextPoll = 0;
	for (;;) {
		const uint64_t now = os_gettime_ns();
		if (now >= nextPoll) {
			PollReceivers();
			nextPoll = now + 500000000ULL;
		}
		std::unique_ptr<VideoFrame> video;
		std::deque<AudioPacket> audio;
		{
			std::unique_lock<std::mutex> lock(qMtx);
			qCv.wait_for(lock, std::chrono::milliseconds(250),
				     [this]() { return stopWorker || pendingVideo || !audioQueue.empty(); });
			if (stopWorker)
				break;
			video = std::move(pendingVideo);
			audio.swap(audioQueue);
		}
		for (const AudioPacket &a : audio)
			SendAudio(a);
		if (video) {
			SendVideo(*video);
			std::lock_guard<std::mutex> lock(qMtx);
			if (pool.size() < 3)
				pool.push_back(std::move(video));
		}
	}
}

void AuxNetOutput::SendVideo(const VideoFrame &f)
{
	const int64_t ts100 = (int64_t)(f.timestamp / 100); // NDI e OMT contano in unità da 100 ns
	if (ndiSender && g_ndi) {
		NDIlib_video_frame_v2_t v;
		v.xres = (int)f.cx;
		v.yres = (int)f.cy;
		v.FourCC = NDIlib_FourCC_video_type_BGRX;
		v.frame_rate_N = (int)fpsNum;
		v.frame_rate_D = (int)fpsDen;
		v.picture_aspect_ratio = (float)f.cx / (float)f.cy;
		v.frame_format_type = NDIlib_frame_format_type_progressive;
		v.timecode = ts100;
		v.p_data = const_cast<uint8_t *>(f.data.data());
		v.line_stride_in_bytes = (int)f.linesize;
		v.p_metadata = nullptr;
		v.timestamp = 0;
		g_ndi->send_send_video_v2(static_cast<NDIlib_send_instance_t>(ndiSender), &v);
	}
	if (omtSender && g_omtOk) {
		OMTMediaFrame m = {};
		m.Type = OMTFrameType_Video;
		m.Timestamp = ts100;
		m.Codec = OMTCodec_BGRA; // senza il flag Alpha viene trattato come BGRX
		m.Width = (int)f.cx;
		m.Height = (int)f.cy;
		m.Stride = (int)f.linesize;
		m.Flags = OMTVideoFlags_None;
		m.FrameRateN = (int)fpsNum;
		m.FrameRateD = (int)fpsDen;
		m.AspectRatio = (float)f.cx / (float)f.cy;
		m.ColorSpace = colorBt601 ? OMTColorSpace_BT601 : OMTColorSpace_BT709;
		m.Data = const_cast<uint8_t *>(f.data.data());
		m.DataLength = (int)f.data.size();
		g_omt.send(static_cast<omt_send_t *>(omtSender), &m);
	}
}

void AuxNetOutput::SendAudio(const AudioPacket &a)
{
	const int64_t ts100 = (int64_t)(a.timestamp / 100);
	if (ndiSender && g_ndi) {
		NDIlib_audio_frame_v3_t f;
		f.sample_rate = (int)a.rate;
		f.no_channels = (int)a.channels;
		f.no_samples = (int)a.frames;
		f.timecode = ts100;
		f.FourCC = NDIlib_FourCC_audio_type_FLTP;
		f.p_data = reinterpret_cast<uint8_t *>(const_cast<float *>(a.data.data()));
		f.channel_stride_in_bytes = (int)(a.frames * sizeof(float));
		f.p_metadata = nullptr;
		f.timestamp = 0;
		g_ndi->send_send_audio_v3(static_cast<NDIlib_send_instance_t>(ndiSender), &f);
	}
	if (omtSender && g_omtOk) {
		OMTMediaFrame m = {};
		m.Type = OMTFrameType_Audio;
		m.Timestamp = ts100;
		m.Codec = OMTCodec_FPA1;
		m.SampleRate = (int)a.rate;
		m.Channels = (int)a.channels;
		m.SamplesPerChannel = (int)a.frames;
		m.Data = const_cast<float *>(a.data.data());
		m.DataLength = (int)(a.data.size() * sizeof(float));
		g_omt.send(static_cast<omt_send_t *>(omtSender), &m);
	}
}
