// Prova del mittente OMT del plugin (src/omt) con il ricevitore ufficiale: libomt e libvmx si caricano
// solo qui, dalla cartella dell'eseguibile, e fanno da controparte.
//
//   omt_selftest check [secondi]        tutte le verifiche; codice di uscita 1 se una fallisce
//   omt_selftest soak <secondi> [uscite] 1080p60 con un ricevitore per uscita
//   omt_selftest crash <nome>           annuncia un'uscita e termina di colpo, senza ritirarla
//   omt_selftest announce <nome> <s>    annuncia un'uscita per qualche secondo
//   omt_selftest official <nome> <s>    lo stesso con il mittente ufficiale, per confronto
//   omt_selftest list <secondi>         sorgenti viste in rete

#include "../src/omt/omt_sender.hpp"
#include "../src/omt/omt_socket.hpp"
#define OMT_NO_AUTOLINK
#include "libomt.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <shellapi.h>
#else
#include <dlfcn.h>
#include <sys/resource.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace {

struct {
	decltype(&omt_receive_create) create;
	decltype(&omt_receive_destroy) destroy;
	decltype(&omt_receive) receive;
	decltype(&omt_receive_setsuggestedquality) quality;
	decltype(&omt_discovery_getaddresses) addresses;
	decltype(&omt_send_create) sendCreate;
	decltype(&omt_send_destroy) sendDestroy;
} lib;

std::string ExeDir()
{
#ifdef _WIN32
	char p[MAX_PATH] = {};
	GetModuleFileNameA(nullptr, p, MAX_PATH);
	std::string s = p;
	return s.substr(0, s.find_last_of('\\') + 1);
#elif defined(__APPLE__)
	char p[4096] = {}, r[4096] = {};
	uint32_t n = sizeof(p);
	_NSGetExecutablePath(p, &n);
	std::string s = realpath(p, r) ? r : p;
	return s.substr(0, s.rfind('/') + 1);
#else
	char p[4096] = {};
	if (readlink("/proc/self/exe", p, sizeof(p) - 1) < 0)
		return "./";
	std::string s = p;
	return s.substr(0, s.rfind('/') + 1);
#endif
}

bool LoadLibrariesForTest()
{
#ifdef _WIN32
	LoadLibraryA((ExeDir() + "libvmx.dll").c_str());
	HMODULE h = LoadLibraryA((ExeDir() + "libomt.dll").c_str());
	auto sym = [h](const char *n) {
		return h ? (void *)GetProcAddress(h, n) : nullptr;
	};
#else
#ifdef __APPLE__
	const std::string ext = ".dylib";
#else
	const std::string ext = ".so";
#endif
	dlopen((ExeDir() + "libvmx" + ext).c_str(), RTLD_NOW);
	void *h = dlopen((ExeDir() + "libomt" + ext).c_str(), RTLD_NOW);
	if (!h)
		printf("%s\n", dlerror());
	auto sym = [h](const char *n) {
		return h ? dlsym(h, n) : nullptr;
	};
#endif
	lib.create = (decltype(lib.create))sym("omt_receive_create");
	lib.destroy = (decltype(lib.destroy))sym("omt_receive_destroy");
	lib.receive = (decltype(lib.receive))sym("omt_receive");
	lib.quality = (decltype(lib.quality))sym("omt_receive_setsuggestedquality");
	lib.addresses = (decltype(lib.addresses))sym("omt_discovery_getaddresses");
	lib.sendCreate = (decltype(lib.sendCreate))sym("omt_send_create");
	lib.sendDestroy = (decltype(lib.sendDestroy))sym("omt_send_destroy");
	return lib.sendCreate && lib.sendDestroy && lib.create && lib.destroy && lib.receive && lib.addresses;
}

int64_t Now()
{
	return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
		       .count() /
	       100;
}

double CpuSeconds()
{
#ifdef _WIN32
	FILETIME c, e, k, u;
	GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
	auto s = [](FILETIME t) {
		return ((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 1e7;
	};
	return s(k) + s(u);
#else
	rusage r = {};
	getrusage(RUSAGE_SELF, &r);
	return r.ru_utime.tv_sec + r.ru_stime.tv_sec + (r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
#endif
}

void Wait(double s)
{
	std::this_thread::sleep_for(std::chrono::duration<double>(s));
}

void Log(bool warning, const std::string &t)
{
	printf("  [%s] %s\n", warning ? "avviso" : "log", t.c_str());
	fflush(stdout);
}

int failures = 0;
void Check(bool ok, const char *what)
{
	printf("%s  %s\n", ok ? "OK    " : "FALLITO", what);
	fflush(stdout);
	failures += ok ? 0 : 1;
}

double Percentile(std::vector<double> v, double p)
{
	if (v.empty())
		return -1;
	std::sort(v.begin(), v.end());
	return v[std::min(v.size() - 1, (size_t)(p * (double)v.size()))];
}

// Sorgente finta a 60 fps: immagine in movimento, un lampo bianco e un bip di 100 ms ogni secondo
class Feeder {
public:
	Feeder(std::vector<Omt::Sender *> s, int w, int h) : senders(std::move(s)), cx(w), cy(h)
	{
		images.resize(8);
		unsigned seed = 1;
		for (int k = 0; k < 8; k++) {
			images[k].resize((size_t)cx * cy * 4);
			for (int y = 0; y < cy; y++)
				for (int x = 0; x < cx; x++) {
					uint8_t *p = &images[k][((size_t)y * cx + x) * 4];
					seed = seed * 1103515245 + 12345;
					const int v = (int)(60 + 30 * sin((x + k * 12) * .013) +
							    25 * cos((y - k * 9) * .021)) +
						      (int)(seed >> 16) % 9;
					p[0] = (uint8_t)v;
					p[1] = (uint8_t)(v + 10);
					p[2] = (uint8_t)(v / 2);
					p[3] = 255;
				}
		}
		white.assign((size_t)cx * cy * 4, 235);
		thread = std::thread(&Feeder::Loop, this);
	}
	~Feeder()
	{
		stop = true;
		thread.join();
	}
	std::vector<double> CallTimes() const { return calls; }

private:
	void Loop()
	{
#ifdef _WIN32
		timeBeginPeriodSafe();
#endif
		const int64_t start = Now();
		std::vector<float> audio(2048);
		int64_t frame = 0, packet = 0;
		while (!stop) {
			const int64_t due = start + frame * 10000000 / 60;
			while (Now() < due)
				std::this_thread::sleep_for(std::chrono::microseconds(500));
			for (int64_t ts; (ts = packet * 1024 * 10000000 / 48000) <= due - start; packet++) {
				for (int i = 0; i < 1024; i++) {
					const double t = ts / 1e7 + i / 48000.0;
					audio[i] = audio[1024 + i] = fmod(t, 1) < .1 ? (float)(.5 * sin(6283.185 * t))
										     : 0.0f;
				}
				for (auto *s : senders)
					s->SendAudio({audio.data(), 1024, 2, 48000, start + ts});
			}
			const bool flash = (due - start) % 10000000 < 999000;
			const int64_t t0 = Now();
			for (auto *s : senders) {
				Omt::VideoFrame f;
				f.data = flash ? white.data() : images[frame % 8].data();
				f.cx = cx;
				f.cy = cy;
				f.linesize = cx * 4;
				f.fpsNum = 60;
				f.timestamp = due;
				s->SendVideo(f);
			}
			if (calls.size() < 100000)
				calls.push_back((Now() - t0) / 1e4);
			frame++;
		}
	}
#ifdef _WIN32
	static void timeBeginPeriodSafe()
	{
		if (HMODULE m = LoadLibraryA("winmm.dll"))
			if (auto f = (UINT(WINAPI *)(UINT))(void *)GetProcAddress(m, "timeBeginPeriod"))
				f(1);
	}
#endif
	std::vector<Omt::Sender *> senders;
	const int cx, cy;
	std::vector<std::vector<uint8_t>> images;
	std::vector<uint8_t> white;
	std::vector<double> calls;
	std::atomic<bool> stop{false};
	std::thread thread;
};

struct Result {
	int cx = 0, cy = 0, channels = 0;
	bool preview = false;
	long video = 0, audio = 0, missed = 0, audioGaps = 0;
	std::vector<double> latency, sync;
	double seconds = 0;
};

Result Receive(omt_receive_t *r, double seconds, double warmup)
{
	Result res;
	const int both = OMTFrameType_Video | OMTFrameType_Audio;
	const int64_t t0 = Now();
	int64_t firstV = 0, lastV = 0, nextA = 0, lastLoud = 0;
	bool lit = false;
	std::vector<int64_t> flashes, beeps;
	while (Now() - t0 < seconds * 1e7) {
		const OMTMediaFrame *f = lib.receive(r, (OMTFrameType)both, 100);
		if (!f)
			continue;
		const int64_t now = Now();
		const bool count = now - t0 > warmup * 1e7;
		if (f->Type == OMTFrameType_Video) {
			res.cx = f->Width;
			res.cy = f->Height;
			res.preview = (f->Flags & OMTVideoFlags_Preview) != 0;
			const uint8_t *p = (const uint8_t *)f->Data;
			const bool bright = p[(size_t)(f->Height / 2) * f->Stride + (f->Width / 4) * 4 + 1] > 150;
			if (count) {
				res.video++;
				if (!firstV)
					firstV = f->Timestamp;
				else
					res.missed += std::max(0L, lround((f->Timestamp - lastV) * 60 / 1e7) - 1);
				if (res.latency.size() < 1000000)
					res.latency.push_back((now - f->Timestamp) / 1e4);
				if (bright && !lit)
					flashes.push_back(f->Timestamp);
			}
			lit = bright;
			lastV = f->Timestamp;
		} else if (f->Type == OMTFrameType_Audio) {
			res.channels = f->Channels;
			if (count) {
				res.audio++;
				if (nextA && std::llabs(f->Timestamp - nextA) > 50000)
					res.audioGaps++;
			}
			nextA = f->Timestamp + (int64_t)f->SamplesPerChannel * 10000000 / f->SampleRate;
			const float *s = (const float *)f->Data;
			for (int i = 0; i < f->SamplesPerChannel; i++) {
				if (fabsf(s[i]) < 0.02f)
					continue;
				const int64_t t = f->Timestamp + (int64_t)i * 10000000 / f->SampleRate;
				if (t - lastLoud > 3000000 && count)
					beeps.push_back(t);
				lastLoud = t;
			}
		}
	}
	for (const int64_t v : flashes) {
		double best = 1e9;
		for (const int64_t b : beeps)
			if (std::abs((double)(b - v)) < std::abs(best))
				best = (double)(b - v);
		if (std::abs(best) < 5e6)
			res.sync.push_back(best / 1e4);
	}
	res.seconds = firstV ? (lastV - firstV) / 1e7 : 0;
	return res;
}

void Print(const Result &r)
{
	printf("  video %dx%d: %ld frame, %.2f fps, %ld saltati, ritardo p50 %.1f p95 %.1f max %.1f ms\n", r.cx, r.cy,
	       r.video, r.seconds > 0 ? (r.video - 1) / r.seconds : 0, r.missed, Percentile(r.latency, .5),
	       Percentile(r.latency, .95), Percentile(r.latency, 1));
	printf("  audio %d canali: %ld pacchetti, %ld buchi; audio meno video: %zu misure, p50 %.1f min %.1f max %.1f ms\n",
	       r.channels, r.audio, r.audioGaps, r.sync.size(), Percentile(r.sync, .5), Percentile(r.sync, 0),
	       Percentile(r.sync, 1));
	fflush(stdout);
}

std::vector<std::string> Sources()
{
	int n = 0;
	char **a = lib.addresses(&n);
	std::vector<std::string> v;
	for (int i = 0; a && i < n; i++)
		v.push_back(a[i]);
	return v;
}

bool WaitForSource(const std::string &name, bool present, double seconds)
{
	const int64_t t0 = Now();
	while (Now() - t0 < seconds * 1e7) {
		const auto v = Sources();
		if ((std::find(v.begin(), v.end(), name) != v.end()) == present) {
			printf("  \"%s\" %s dopo %.1f s\n", name.c_str(), present ? "vista" : "sparita",
			       (Now() - t0) / 1e7);
			return true;
		}
		Wait(.2);
	}
	return false;
}

omt_receive_t *Open(const std::string &address, int flags = OMTReceiveFlags_None)
{
	return lib.create(address.c_str(), (OMTFrameType)(OMTFrameType_Video | OMTFrameType_Audio),
			  OMTPreferredVideoFormat_UYVY, (OMTReceiveFlags)flags);
}

std::string Url(const Omt::Sender &s)
{
	return "omt://127.0.0.1:" + std::to_string(s.Port());
}

Omt::Socket RawConnect(int port)
{
	const Omt::Socket s = ::socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in a = {};
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	return ::connect(s, (sockaddr *)&a, sizeof(a)) == 0 ? s : Omt::kNoSocket;
}

std::string Command(const char *xml)
{
	std::string b(16, '\0');
	b[0] = 1;
	b[1] = 1;
	const int32_t len = (int32_t)strlen(xml) + 1;
	memcpy(&b[12], &len, 4);
	return b + std::string(xml, (size_t)len);
}

std::unique_ptr<Omt::Sender> Create(const std::string &name)
{
	std::string error;
	auto s = Omt::Sender::Create(name, Log, error);
	if (!s)
		printf("  %s\n", error.c_str());
	return s;
}

void CheckAll(double seconds)
{
	const std::string name1 = "Prova uno", name2 = "Sala è 2.0";
	auto a = Create(name1), b = Create(name2);
	Check(a && b, "due uscite insieme");
	if (!a || !b)
		return;
	Check(a->Port() != b->Port(), "ognuna con la sua porta");
	const bool seen1 = WaitForSource(Omt::FullName(name1), true, 20);
	Check(seen1, "annuncio in rete, nome semplice");
	{ // stesso nome del mittente ufficiale, qualunque cosa ne faccia il sistema
		omt_send_t *official = lib.sendCreate(("Uff. " + name2).c_str(), OMTQuality_Default);
		std::string ours, theirs;
		for (int i = 0; i < 100 && (ours.empty() || theirs.empty()); i++) {
			Wait(.2);
			for (const auto &x : Sources()) {
				if (x.find("(Uff") != std::string::npos)
					theirs = x;
				else if (x.find("(Sala") != std::string::npos)
					ours = x;
			}
		}
		printf("  plugin \"%s\", libomt \"%s\"\n", ours.c_str(), theirs.c_str());
		const size_t p1 = ours.find("Sala"), p2 = theirs.find("Sala");
		Check(p1 != std::string::npos && p2 != std::string::npos && ours.substr(p1) == theirs.substr(p2),
		      "annuncio in rete, nome con accento e punto");
		lib.sendDestroy(official);
	}
	Check(a->Connections() == 0, "nessun ricevitore all'inizio");

	Feeder feed({a.get(), b.get()}, 1920, 1080);
	omt_receive_t *r = Open(seen1 ? Omt::FullName(name1) : Url(*a));
	Result res = Receive(r, seconds, 3);
	Print(res);
	Check(res.cx == 1920 && res.cy == 1080 && res.channels == 2, "video 1920x1080 e audio a 2 canali");
	Check(res.video > (seconds - 3) * 55, "frame ricevuti");
	Check(res.sync.size() > 1 && std::abs(Percentile(res.sync, .5)) < 20, "audio e video allineati");
	Check(a->Connections() > 0 && b->Connections() == 0, "conteggio dei ricevitori per uscita");

	{ // il tally di un ricevitore arriva agli altri (libomt lato ricevitore non lo riporta: si legge a mano)
		const Omt::Socket x = RawConnect(a->Port()), y = RawConnect(a->Port());
		std::string c = Command("<OMTSubscribe Metadata=\"true\" />");
		::send(y, c.data(), (int)c.size(), 0);
		Wait(.3);
		c = Command("<OMTTally Preview=\"false\" Program==\"true\" />");
		::send(x, c.data(), (int)c.size(), 0);
		Wait(.3);
		char buf[1000] = {};
		const int n = (int)::recv(y, buf, sizeof(buf), 0);
		Check(n > 0 && std::string(buf, (size_t)n).find("Program==\"true\"") != std::string::npos,
		      "tally comunicato agli altri ricevitori");
		Omt::CloseSocket(x);
		Omt::CloseSocket(y);
	}
	if (lib.quality) {
		for (const auto q : {OMTQuality_High, OMTQuality_Low}) {
			lib.quality(r, q);
			const Result x = Receive(r, 2, .5);
			Check(x.video > 60, q == OMTQuality_High ? "qualità alta" : "qualità bassa");
		}
	}
	omt_receive_t *p = Open(Url(*a), OMTReceiveFlags_Preview);
	res = Receive(p, 3, 1);
	Check(res.video > 60 && res.cx <= 240, "anteprima a un ottavo");
	lib.destroy(p);

	{ // dati che non sono OMT, e connessioni lasciate a metà
		for (int i = 0; i < 20; i++) {
			const Omt::Socket s = RawConnect(a->Port());
			const std::string bad = i % 2 ? std::string("GET / HTTP/1.1\r\n\r\n")
						      : std::string(500, (char)0xFF);
			::send(s, bad.data(), (int)bad.size(), 0);
			if (i % 3 == 0)
				Omt::CloseSocket(s);
		}
		const Result x = Receive(r, 2, .5);
		Check(x.video > 60, "dati estranei non disturbano lo stream");
	}
	{ // un ricevitore che non legge non deve rallentare gli altri
		const Omt::Socket s = RawConnect(a->Port());
		const std::string c = Command("<OMTSubscribe Video=\"true\" />");
		::send(s, c.data(), (int)c.size(), 0);
		const Result x = Receive(r, 4, 1);
		Print(x);
		Check(x.video > 150, "un ricevitore bloccato non rallenta gli altri");
		const int64_t t0 = Now();
		auto extra = Create("Prova tre");
		const Omt::Socket s2 = extra ? RawConnect(extra->Port()) : Omt::kNoSocket;
		Wait(.3);
		extra.reset();
		Check((Now() - t0) / 1e7 < 1.0, "chiusura rapida con un ricevitore collegato");
		Omt::CloseSocket(s);
		if (s2 != Omt::kNoSocket)
			Omt::CloseSocket(s2);
	}
	lib.destroy(r);
	Wait(1.5);
	Check(a->Connections() <= 14 && b->Connections() == 0, "ricevitore scollegato");
}

} // namespace

int main(int argc, char **argv)
{
#ifdef _WIN32
	std::vector<std::string> utf8;
	std::vector<char *> args; // gli argomenti di main arrivano nella codifica locale, qui serve UTF-8
	LPWSTR *w = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i = 0; i < argc; i++) {
		char b[1024] = {};
		WideCharToMultiByte(CP_UTF8, 0, w[i], -1, b, sizeof(b), nullptr, nullptr);
		utf8.push_back(b);
	}
	for (auto &x : utf8)
		args.push_back(x.data());
	argv = args.data();
#endif
	const std::string mode = argc > 1 ? argv[1] : "check";
	auto arg = [&](int i, double d) {
		return argc > i ? atof(argv[i]) : d;
	};
	if (mode == "crash" || mode == "announce") {
		auto s = Create(argc > 2 ? argv[2] : "Prova");
		Wait(arg(3, 5));
		if (mode == "crash") {
#ifdef _WIN32
			TerminateProcess(GetCurrentProcess(), 0);
#endif
			_Exit(0);
		}
		s.reset();
		Omt::StopAnnouncing();
		return 0;
	}
	if (!LoadLibrariesForTest()) {
		printf("libomt e libvmx non trovate accanto al programma\n");
		return 2;
	}
	if (mode == "official") { // come announce, ma con il mittente ufficiale
		lib.sendCreate(argc > 2 ? argv[2] : "Prova", OMTQuality_Default);
		Wait(arg(3, 5));
		return 0;
	}
	if (mode == "list") {
		Sources();
		Wait(arg(2, 5));
		for (const auto &s : Sources())
			printf("  %s\n", s.c_str());
	} else if (mode == "soak") {
		const double secs = arg(2, 60);
		const int outputs = (int)arg(3, 1);
		std::vector<std::unique_ptr<Omt::Sender>> s;
		std::vector<Omt::Sender *> raw;
		for (int i = 0; i < outputs; i++) {
			s.push_back(Create("Prova lunga " + std::to_string(i + 1)));
			if (!s.back())
				return 1;
			raw.push_back(s.back().get());
		}
		std::vector<Result> res((size_t)outputs);
		{
			Feeder feed(raw, 1920, 1080);
			const double cpu = CpuSeconds();
			const int64_t t0 = Now();
			std::vector<std::thread> t;
			for (int i = 0; i < outputs; i++)
				t.emplace_back([&, i]() {
					omt_receive_t *r = Open(Url(*raw[(size_t)i]));
					res[(size_t)i] = Receive(r, secs, 5);
					lib.destroy(r);
				});
			for (auto &x : t)
				x.join();
			printf("CPU (mittente e ricevitori insieme): %.0f%% di un core; invio di un frame p50 %.2f p99 %.2f ms\n",
			       100 * (CpuSeconds() - cpu) / ((Now() - t0) / 1e7), Percentile(feed.CallTimes(), .5),
			       Percentile(feed.CallTimes(), .99));
		}
		for (const Result &r : res) {
			Print(r);
			Check(r.video > (secs - 5) * 55, "frame ricevuti");
		}
	} else {
		const std::string gone = Omt::FullName("Prova uno");
		CheckAll(arg(2, 12));
		Check(WaitForSource(gone, false, 20), "annuncio ritirato alla chiusura");
		const int64_t t0 = Now();
		Omt::StopAnnouncing();
		Check((Now() - t0) / 1e7 < 4, "chiusura degli annunci");
	}
	printf(failures ? "\n%d verifiche fallite\n" : "\nTutto a posto\n", failures);
	fflush(stdout);
#ifdef _WIN32
	TerminateProcess(GetCurrentProcess(), failures ? 1 : 0); // il runtime .NET di libomt ha ancora i suoi thread
#endif
	_Exit(failures ? 1 : 0);
}
