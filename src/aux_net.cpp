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
#include "omt/omt_sender.hpp"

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

// ---- NDI
//
// Si carica solo quando si accende un'uscita NDI. Il runtime è uno solo per tutto il computer: se un
// altro plugin (DistroAV) l'ha già caricato si usa quella stessa copia, e alla chiusura non la si
// spegne, perché potrebbe essere ancora in uso.

LibHandle g_ndiLib = nullptr;
const NDIlib_v6 *g_ndi = nullptr;
bool g_ndiShared = false;

// Percorsi completi, in ordine di preferenza
std::vector<std::string> NdiPaths()
{
	std::vector<std::string> paths;
#ifdef _WIN32
	for (const char *var : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) {
		std::string d = EnvDir(var);
		if (!d.empty())
			paths.push_back(d + "\\" NDILIB_LIBRARY_NAME);
	}
	wchar_t found[MAX_PATH]; // nel percorso di sistema
	const DWORD n = SearchPathA(nullptr, NDILIB_LIBRARY_NAME, nullptr, 0, nullptr, nullptr)
				? SearchPathW(nullptr, L"" NDILIB_LIBRARY_NAME, nullptr, MAX_PATH, found, nullptr)
				: 0;
	if (n > 0 && n < MAX_PATH) {
		char *utf8 = nullptr;
		if (os_wcs_to_utf8_ptr(found, 0, &utf8) && utf8)
			paths.push_back(utf8);
		bfree(utf8);
	}
#elif defined(__APPLE__)
	for (const char *var : {"NDI_RUNTIME_DIR_V6", "NDI_RUNTIME_DIR_V5"}) {
		std::string d = EnvDir(var);
		if (!d.empty())
			paths.push_back(d + "/libndi.dylib");
	}
	paths.push_back("/usr/local/lib/libndi.dylib");
	paths.push_back("/Library/NDI SDK for Apple/lib/macOS/libndi.dylib");
#else
	for (const char *dir : {"/usr/lib", "/usr/lib64", "/usr/local/lib", "/usr/lib/x86_64-linux-gnu"})
		for (const char *file : {"/libndi.so.6", "/libndi.so.5"})
			paths.push_back(std::string(dir) + file);
#endif
	return paths;
}

// La copia già in memoria, se c'è (con un riferimento in più)
LibHandle LoadedNdi(const std::vector<std::string> &paths, std::string &path)
{
#ifdef _WIN32
	(void)paths;
	HMODULE h = nullptr;
	if (!GetModuleHandleExA(0, NDILIB_LIBRARY_NAME, &h))
		return nullptr;
	path = NDILIB_LIBRARY_NAME;
	return h;
#else
	for (const std::string &p : paths) {
		if (void *h = dlopen(p.c_str(), RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD)) {
			path = p;
			return h;
		}
	}
	return nullptr;
#endif
}

// Solo un controllo sui file: non carica niente
bool NdiInstalled()
{
	const std::vector<std::string> paths = NdiPaths();
	return std::any_of(paths.begin(), paths.end(), [](const std::string &p) { return os_file_exists(p.c_str()); });
}

bool UseNdi(LibHandle h, const std::string &path, bool shared)
{
	using LoadFn = const NDIlib_v6 *(*)(void);
	auto load = reinterpret_cast<LoadFn>(Sym(h, "NDIlib_v6_load"));
	const NDIlib_v6 *api = load ? load() : nullptr;
	if (!api || !api->initialize || !api->initialize()) {
		obs_log(LOG_WARNING, "runtime NDI trovato ma non inizializzato: %s", path.c_str());
		FreeLib(h);
		return false;
	}
	g_ndiLib = h;
	g_ndi = api;
	g_ndiShared = shared;
	obs_log(LOG_INFO, "runtime NDI %s: %s (%s)", shared ? "già caricato da un altro plugin" : "caricato",
		path.c_str(), api->version ? api->version() : "?");
	return true;
}

const NDIlib_v6 *Ndi()
{
	if (g_ndi)
		return g_ndi;
	const std::vector<std::string> paths = NdiPaths();
	std::string path;
	if (LibHandle h = LoadedNdi(paths, path))
		return UseNdi(h, path, true) ? g_ndi : nullptr; // mai una seconda copia accanto alla prima
	for (const std::string &p : paths) {
		LibHandle h = LoadLib(p);
		if (h && UseNdi(h, p, false))
			return g_ndi;
	}
	obs_log(LOG_INFO, "runtime NDI non trovato: le uscite NDI non sono disponibili");
	return nullptr;
}

// ---- OMT: il mittente è compilato nel plugin (src/omt), non c'è niente da caricare

void OmtLog(bool warning, const std::string &text)
{
	obs_log(warning ? LOG_WARNING : LOG_INFO, "%s", text.c_str());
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
	return NdiInstalled();
}

bool OmtAvailable()
{
	return Omt::Supported();
}

bool Available(Protocol p)
{
	return p == Protocol::Ndi ? NdiAvailable() : OmtAvailable();
}

void Unload()
{
	Omt::StopAnnouncing();
	if (g_ndi && !g_ndiShared) {
		g_ndi->destroy();
		FreeLib(g_ndiLib);
	}
	g_ndi = nullptr;
	g_ndiLib = nullptr;
}

const char *NdiDownloadUrl()
{
	return "https://ndi.video/tools/";
}

} // namespace AuxNet

// ---------------------------------------------------------------- AuxNetOutput

AuxNetOutput::AuxNetOutput() = default;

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
	// Il runtime NDI c'è, ma va anche caricato: succede solo qui, quando si accende un'uscita NDI
	if (on && p == AuxNet::Protocol::Ndi && !Ndi())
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
		std::string error;
		omtSender = Omt::Sender::Create(n, OmtLog, error);
		if (!omtSender)
			obs_log(LOG_WARNING, "impossibile creare l'uscita OMT \"%s\": %s", n.c_str(), error.c_str());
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
	omtSender.reset();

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
			audioAdjust = audioNext = 0;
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
	AuxNetOutput *self = static_cast<AuxNetOutput *>(param);
	audio_t *out = obs_get_audio();
	if (!audio || !audio->frames || !out)
		return;
	// Le fonti possono contare il tempo a modo loro (un file, dall'inizio del file) e qui OBS passa
	// l'orario originale: si riporta all'orologio di OBS, quello del video, con la stessa regola che usa
	// OBS per il suo mix (source_output_audio_data in obs-source.c).
	constexpr uint64_t kMaxVariation = 2000000000ULL;
	auto distance = [](uint64_t a, uint64_t b) {
		return a > b ? a - b : b - a;
	};
	const uint64_t now = os_gettime_ns();
	if (distance(audio->timestamp, now) < kMaxVariation)
		self->audioAdjust = 0;
	else if (!self->audioNext || distance(audio->timestamp, self->audioNext) > kMaxVariation)
		self->audioAdjust = now - audio->timestamp; // può andare sotto zero: torna giusto sommando
	self->audioNext = audio->timestamp +
			  (uint64_t)audio->frames * 1000000000ULL / std::max(audio_output_get_sample_rate(out), 1u);
	struct audio_data a = *audio;
	a.timestamp += self->audioAdjust;
	self->PushAudio(&a, muted);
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
	if (omtSender)
		n += omtSender->Connections();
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
	if (omtSender) {
		Omt::VideoFrame v;
		v.data = f.data.data();
		v.cx = (int)f.cx;
		v.cy = (int)f.cy;
		v.linesize = (int)f.linesize;
		v.fpsNum = (int)fpsNum;
		v.fpsDen = (int)fpsDen;
		v.bt601 = colorBt601;
		v.timestamp = ts100;
		omtSender->SendVideo(v);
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
	if (omtSender) {
		Omt::AudioPacket p;
		p.data = a.data.data();
		p.frames = (int)a.frames;
		p.channels = (int)a.channels;
		p.rate = (int)a.rate;
		p.timestamp = ts100;
		omtSender->SendAudio(p);
	}
}
