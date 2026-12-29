#include "omt_sender.hpp"
#include "omt_socket.hpp"
#include "vmx/vmxcodec.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>
#endif

namespace Omt {

namespace {

// Stessi valori di libomtnet (OMTConstants.cs)
constexpr int kPortStart = 6400, kPortEnd = 6600;
constexpr size_t kMaxVideo = 10485760, kMaxAudio = 1048576, kMaxMetadata = 1048576;
constexpr int kMaxChannels = 32;
// In attesa per ogni connessione, oltre a quello in corso di invio
constexpr size_t kVideoQueue = 3, kAudioQueue = 32, kMetadataQueue = 64;
constexpr size_t kMaxConnections = 64;

enum Type : uint8_t { kMetadata = 1, kVideo = 2, kAudio = 4 };
constexpr size_t kHeader = 16, kVideoHeader = 32, kAudioHeader = 24;
constexpr int32_t kCodecVmx1 = 0x31584D56, kCodecFpa1 = 0x31415046;
constexpr int32_t kFlagPreview = 8;

enum Quality { kDefault = 0, kLow = 1, kMedium = 50, kHigh = 100 };

// Il protocollo confronta queste stringhe così come sono, "==" compreso
constexpr const char *kTally[] = {
	R"(<OMTTally Preview="false" Program=="false" />)",
	R"(<OMTTally Preview="true" Program=="false" />)",
	R"(<OMTTally Preview="false" Program=="true" />)",
	R"(<OMTTally Preview="true" Program=="true" />)",
};

using Buffer = std::vector<uint8_t>;
using SharedBuffer = std::shared_ptr<Buffer>;

// Tutti i processori supportati sono little-endian, come il protocollo
template<class T> uint8_t *Put(uint8_t *p, T v)
{
	memcpy(p, &v, sizeof(v));
	return p + sizeof(v);
}

uint8_t *PutHeader(uint8_t *p, Type type, int64_t timestamp, size_t dataLength)
{
	p = Put<uint8_t>(p, 1); // versione
	p = Put<uint8_t>(p, type);
	p = Put<int64_t>(p, timestamp);
	p = Put<uint16_t>(p, 0); // niente metadati per frame
	return Put<int32_t>(p, (int32_t)dataLength);
}

SharedBuffer MetadataFrame(const char *xml)
{
	const size_t len = strlen(xml) + 1; // con lo zero finale
	auto b = std::make_shared<Buffer>(kHeader + len);
	memcpy(PutHeader(b->data(), kMetadata, 0, len), xml, len);
	return b;
}

// ---- un ricevitore collegato

class Connection {
public:
	Connection(Socket s, std::function<void()> changed) : sock(s), onChanged(std::move(changed))
	{
		reader = std::thread(&Connection::ReadLoop, this);
		writer = std::thread(&Connection::WriteLoop, this);
	}
	~Connection()
	{
		Close();
		reader.join();
		writer.join();
		CloseSocket(sock);
	}

	// Non aspetta: i thread escono entro qualche decina di millisecondi
	void Close()
	{
		{
			std::lock_guard<std::mutex> lock(mtx);
			closed = true;
		}
		cv.notify_all();
	}

	bool Closed() const { return closed; }
	bool Wants(Type t) const { return !closed && (subscriptions & t) != 0; }
	bool Preview() const { return preview; }
	int SuggestedQuality() const { return quality; }
	int Tally() const { return closed ? 0 : tally.load(); }

	void Queue(Type type, const SharedBuffer &b, size_t length)
	{
		{
			std::lock_guard<std::mutex> lock(mtx);
			size_t &count = type == kVideo ? videoQueued : type == kAudio ? audioQueued : metaQueued;
			const size_t limit = type == kVideo   ? kVideoQueue
					     : type == kAudio ? kAudioQueue
							      : kMetadataQueue;
			if (closed || count >= limit)
				return; // ricevitore in ritardo: questo frame lo perde
			count++;
			queue.push_back({type, b, length});
		}
		cv.notify_one();
	}

private:
	struct Item {
		Type type;
		SharedBuffer data;
		size_t length;
	};

	void WriteLoop()
	{
		for (;;) {
			Item item;
			{
				std::unique_lock<std::mutex> lock(mtx);
				cv.wait(lock, [this]() { return closed || !queue.empty(); });
				if (closed)
					return;
				item = std::move(queue.front());
				queue.pop_front();
				(item.type == kVideo ? videoQueued : item.type == kAudio ? audioQueued : metaQueued)--;
			}
			size_t at = 0;
			while (at < item.length) {
				if (closed)
					return;
				const long n = SendSome(sock, item.data->data() + at, item.length - at);
				if (n < 0) {
					Close();
					return;
				}
				at += (size_t)n;
				if (n == 0)
					PollOne(sock, POLLOUT, 50);
			}
		}
	}

	bool ReadExactly(uint8_t *p, size_t n)
	{
		while (n) {
			if (closed)
				return false;
			const long r = ReceiveSome(sock, p, n);
			if (r < 0)
				return false;
			p += r;
			n -= (size_t)r;
			if (r == 0)
				PollOne(sock, POLLIN, 50);
		}
		return true;
	}

	void ReadLoop()
	{
		uint8_t h[kHeader];
		Buffer data;
		while (ReadExactly(h, sizeof(h))) {
			int32_t len = 0;
			memcpy(&len, h + 12, sizeof(len));
			if (h[0] != 1 || len < 0 || (size_t)len > kMaxMetadata)
				break; // non è un ricevitore OMT
			data.resize((size_t)len);
			if (!ReadExactly(data.data(), data.size()))
				break;
			if (h[1] == kMetadata)
				Command(std::string(reinterpret_cast<const char *>(data.data()),
						    strnlen(reinterpret_cast<const char *>(data.data()), data.size())));
		}
		Close();
		onChanged();
	}

	void Command(const std::string &xml)
	{
		static const std::string kQuality = "<OMTSettings Quality=\"";
		if (xml == R"(<OMTSubscribe Video="true" />)") {
			subscriptions |= kVideo;
		} else if (xml == R"(<OMTSubscribe Audio="true" />)") {
			subscriptions |= kAudio;
		} else if (xml == R"(<OMTSubscribe Metadata="true" />)") {
			subscriptions |= kMetadata;
		} else if (xml == R"(<OMTSettings Preview="true" />)") {
			preview = true;
		} else if (xml == R"(<OMTSettings Preview="false" />)") {
			preview = false;
		} else if (xml.compare(0, kQuality.size(), kQuality) == 0) {
			const std::string q =
				xml.substr(kQuality.size(), xml.find('"', kQuality.size()) - kQuality.size());
			quality = q == "Low" ? kLow : q == "Medium" ? kMedium : q == "High" ? kHigh : kDefault;
		} else {
			for (int i = 0; i < 4; i++)
				if (xml == kTally[i] && tally.exchange(i) != i)
					onChanged();
		}
	}

	const Socket sock;
	const std::function<void()> onChanged;
	std::atomic<bool> closed{false};
	std::atomic<int> subscriptions{0}, quality{kDefault}, tally{0};
	std::atomic<bool> preview{false};
	std::mutex mtx;
	std::condition_variable cv;
	std::deque<Item> queue;
	size_t videoQueued = 0, audioQueued = 0, metaQueued = 0;
	std::thread reader, writer; // per ultimi: partono quando il resto è pronto
};

Socket Listen(int port)
{
	// IPv6 e IPv4 insieme; se il sistema non ha IPv6, solo IPv4
	for (const int family : {AF_INET6, AF_INET}) {
		const Socket s = ::socket(family, SOCK_STREAM, IPPROTO_TCP);
		if (s == kNoSocket)
			continue;
		PrepareSocket(s);
#ifdef _WIN32
		SetOption(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
		SetOption(s, SOL_SOCKET, SO_REUSEADDR, 1); // riusa subito la porta di uno stream appena chiuso
#endif
		sockaddr_storage a = {};
		socklen_t len;
		if (family == AF_INET6) {
			SetOption(s, IPPROTO_IPV6, IPV6_V6ONLY, 0);
			auto *v6 = reinterpret_cast<sockaddr_in6 *>(&a);
			v6->sin6_family = AF_INET6;
			v6->sin6_port = htons((uint16_t)port);
			len = sizeof(*v6);
		} else {
			auto *v4 = reinterpret_cast<sockaddr_in *>(&a);
			v4->sin_family = AF_INET;
			v4->sin_port = htons((uint16_t)port);
			len = sizeof(*v4);
		}
		if (::bind(s, reinterpret_cast<sockaddr *>(&a), len) == 0 && ::listen(s, 8) == 0)
			return s;
#ifdef _WIN32
		const bool noIpv6 = WSAGetLastError() == WSAEADDRNOTAVAIL;
#else
		const bool noIpv6 = errno == EADDRNOTAVAIL;
#endif
		CloseSocket(s);
		if (!noIpv6)
			return kNoSocket; // porta occupata: provare solo IPv4 la dividerebbe con un altro
	}
	return kNoSocket;
}

int PortSetting(const char *key, int fallback)
{
	const int v = atoi(Setting(key).c_str());
	return v > 0 && v < 65536 ? v : fallback;
}

} // namespace

bool Supported()
{
#if defined(_MSC_VER) && defined(_M_X64)
	int r[4] = {};
	__cpuid(r, 1);
	if (!(r[2] & (1 << 27)) || (_xgetbv(0) & 6) != 6) // il sistema salva i registri AVX
		return false;
	__cpuidex(r, 7, 0);
	return (r[1] & (1 << 5)) && (r[1] & (1 << 8)); // AVX2 e BMI2
#elif defined(__x86_64__)
	return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2");
#else
	return true;
#endif
}

// ---------------------------------------------------------------- Sender

struct Sender::Impl {
	std::string fullName;
	int port = 0;
	Socket listener = kNoSocket;
	std::thread acceptor;
	std::atomic<bool> stop{false};

	mutable std::mutex mtx;
	std::vector<std::shared_ptr<Connection>> connections;
	std::atomic<bool> changed{false};
	int lastTally = 0;

	VMX_INSTANCE *codec = nullptr;
	int codecCx = 0, codecCy = 0, codecFps = 0;
	VMX_PROFILE codecProfile = VMX_PROFILE_OMT_SQ;
	bool codecBt601 = false;
	std::vector<SharedBuffer> pool;

	~Impl()
	{
		stop = true;
		if (acceptor.joinable())
			acceptor.join();
		for (const auto &c : connections)
			c->Close(); // tutte insieme, poi si aspettano
		connections.clear();
		if (listener != kNoSocket)
			CloseSocket(listener);
		if (codec)
			VMX_Destroy(codec);
	}

	std::vector<std::shared_ptr<Connection>> List() const
	{
		std::lock_guard<std::mutex> lock(mtx);
		return connections;
	}

	void AcceptLoop()
	{
		while (!stop) {
			const int ready = PollOne(listener, POLLIN, 50);
			if (changed.exchange(false))
				Refresh();
			if (ready <= 0)
				continue;
			const Socket s = ::accept(listener, nullptr, nullptr);
			if (s == kNoSocket) {
				// Per esempio troppi file aperti: senza pausa girerebbe a vuoto
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
				continue;
			}
			PrepareSocket(s);
			SetOption(s, IPPROTO_TCP, TCP_NODELAY, 1);
			SetOption(s, SOL_SOCKET, SO_SNDBUF, 256 * 1024);
			SetOption(s, SOL_SOCKET, SO_KEEPALIVE, 1); // si accorge dei ricevitori spariti dalla rete
#if defined(__APPLE__)
			SetOption(s, IPPROTO_TCP, TCP_KEEPALIVE, 5);
#elif defined(TCP_KEEPIDLE)
			SetOption(s, IPPROTO_TCP, TCP_KEEPIDLE, 5);
#endif
			if (List().size() >= kMaxConnections) {
				CloseSocket(s);
				continue;
			}
			auto c = std::make_shared<Connection>(s, [this]() { changed = true; });
			const SharedBuffer tally = MetadataFrame(kTally[lastTally]);
			c->Queue(kMetadata, tally, tally->size());
			std::lock_guard<std::mutex> lock(mtx);
			connections.push_back(std::move(c));
		}
	}

	// Toglie le connessioni chiuse e comunica a tutti il tally complessivo
	void Refresh()
	{
		std::vector<std::shared_ptr<Connection>> gone; // si distruggono fuori dal lock
		{
			std::lock_guard<std::mutex> lock(mtx);
			for (size_t i = 0; i < connections.size();) {
				if (connections[i]->Closed()) {
					gone.push_back(std::move(connections[i]));
					connections.erase(connections.begin() + (long)i);
				} else {
					i++;
				}
			}
		}
		gone.clear();
		int tally = 0;
		const auto list = List();
		for (const auto &c : list)
			tally |= c->Tally();
		if (tally == lastTally)
			return;
		lastTally = tally;
		const SharedBuffer b = MetadataFrame(kTally[tally]);
		for (const auto &c : list)
			if (c->Wants(kMetadata))
				c->Queue(kMetadata, b, b->size());
	}

	// Un buffer che nessuna connessione sta ancora inviando
	SharedBuffer FreeBuffer(size_t size)
	{
		for (auto &b : pool) {
			if (b.use_count() == 1) {
				if (b->size() < size)
					b->resize(size);
				return b;
			}
		}
		auto b = std::make_shared<Buffer>(size);
		if (pool.size() < 8)
			pool.push_back(b);
		return b;
	}

	void PrepareCodec(const VideoFrame &f, int suggested)
	{
		const VMX_PROFILE profile = suggested >= kHigh     ? VMX_PROFILE_OMT_HQ
					    : suggested >= kMedium ? VMX_PROFILE_OMT_SQ
					    : suggested >= kLow    ? VMX_PROFILE_OMT_LQ
								   : VMX_PROFILE_OMT_SQ;
		const int fps = f.fpsNum / std::max(f.fpsDen, 1);
		if (codec && codecCx == f.cx && codecCy == f.cy && codecProfile == profile && codecBt601 == f.bt601 &&
		    codecFps == fps)
			return;
		int last = -1; // la qualità raggiunta si conserva, così l'immagine non cala per un attimo
		if (codec) {
			last = VMX_GetQuality(codec);
			VMX_Destroy(codec);
		}
		codec = VMX_Create({f.cx, f.cy}, profile, f.bt601 ? VMX_COLORSPACE_BT601 : VMX_COLORSPACE_BT709);
		codecCx = f.cx;
		codecCy = f.cy;
		codecProfile = profile;
		codecBt601 = f.bt601;
		codecFps = fps;
		if (!codec)
			return;
		if (fps > 60)
			VMX_SetThreads(codec, VMX_GetThreads(codec) * 2);
		if (last >= 0)
			VMX_SetQuality(codec, last);
	}
};

Sender::Sender(std::unique_ptr<Impl> i) : impl(std::move(i)) {}

std::unique_ptr<Sender> Sender::Create(const std::string &name, LogFn log, std::string &error)
{
	if (!Supported()) {
		error = "il processore non ha le istruzioni AVX2";
		return nullptr;
	}
	if (!StartSockets()) {
		error = "rete non disponibile";
		return nullptr;
	}
	auto i = std::make_unique<Impl>();
	const int first = PortSetting("NetworkPortStart", kPortStart), last = PortSetting("NetworkPortEnd", kPortEnd);
	for (int p = first; p <= last && i->listener == kNoSocket; p++) {
		i->listener = Listen(p);
		i->port = p;
	}
	if (i->listener == kNoSocket) {
		error = "nessuna porta libera tra " + std::to_string(first) + " e " + std::to_string(last);
		return nullptr;
	}
	i->fullName = FullName(name);
	i->acceptor = std::thread(&Impl::AcceptLoop, i.get());
	Announce(i->fullName, (uint16_t)i->port, log);
	return std::unique_ptr<Sender>(new Sender(std::move(i)));
}

Sender::~Sender()
{
	Withdraw(impl->fullName, (uint16_t)impl->port);
}

int Sender::Port() const
{
	return impl->port;
}

int Sender::Connections() const
{
	std::lock_guard<std::mutex> lock(impl->mtx);
	return (int)impl->connections.size();
}

void Sender::SendVideo(const VideoFrame &f)
{
	if (!f.data || f.cx < 16 || f.cy < 16 || f.linesize < f.cx * 4)
		return;
	const auto list = impl->List();
	bool wanted = false;
	int suggested = kDefault;
	for (const auto &c : list) {
		if (c->Wants(kVideo)) {
			wanted = true;
			suggested = std::max(suggested, c->SuggestedQuality());
		}
	}
	if (!wanted)
		return;
	impl->PrepareCodec(f, suggested);
	if (!impl->codec || VMX_EncodeBGRA(impl->codec, const_cast<BYTE *>(f.data), f.linesize, 0) != VMX_ERR_OK)
		return;

	// Il codec scrive direttamente dopo le intestazioni
	constexpr size_t kPrefix = kHeader + kVideoHeader;
	const size_t capacity = (size_t)f.cx * (size_t)f.cy * 4;
	const SharedBuffer b = impl->FreeBuffer(kPrefix + capacity);
	const int len = VMX_SaveTo(impl->codec, b->data() + kPrefix, (int)capacity);
	if (len <= 0 || kPrefix + (size_t)len > kMaxVideo)
		return;
	auto header = [&f](uint8_t *p, size_t data, int32_t flags) {
		p = PutHeader(p, kVideo, f.timestamp, kVideoHeader + data);
		p = Put<int32_t>(p, kCodecVmx1);
		p = Put<int32_t>(p, f.cx);
		p = Put<int32_t>(p, f.cy);
		p = Put<int32_t>(p, f.fpsNum);
		p = Put<int32_t>(p, f.fpsDen);
		p = Put<float>(p, (float)f.cx / (float)f.cy);
		p = Put<int32_t>(p, flags);
		Put<int32_t>(p, f.bt601 ? 601 : 709);
	};
	header(b->data(), (size_t)len, 0);

	SharedBuffer small; // anteprima: solo la prima parte del frame, quanto basta per un ottavo
	for (const auto &c : list) {
		if (!c->Wants(kVideo))
			continue;
		if (!c->Preview()) {
			c->Queue(kVideo, b, kPrefix + (size_t)len);
			continue;
		}
		if (!small) {
			const size_t n = (size_t)std::clamp(VMX_GetEncodedPreviewLength(impl->codec), 0, len);
			small = std::make_shared<Buffer>(kPrefix + n);
			header(small->data(), n, kFlagPreview);
			memcpy(small->data() + kPrefix, b->data() + kPrefix, n);
		}
		c->Queue(kVideo, small, small->size());
	}
}

void Sender::SendAudio(const AudioPacket &a)
{
	if (!a.data || a.frames <= 0 || a.rate <= 0 || a.channels <= 0 || a.channels > kMaxChannels)
		return;
	const size_t plane = (size_t)a.frames * sizeof(float);
	if (plane * (size_t)a.channels > kMaxAudio)
		return;
	const auto list = impl->List();
	if (std::none_of(list.begin(), list.end(), [](const auto &c) { return c->Wants(kAudio); }))
		return;

	constexpr size_t kPrefix = kHeader + kAudioHeader;
	auto b = std::make_shared<Buffer>(kPrefix + plane * (size_t)a.channels);
	uint32_t active = 0; // i canali muti non si inviano: il ricevitore li riempie di silenzio
	size_t at = kPrefix;
	for (int ch = 0; ch < a.channels; ch++) {
		const float *s = a.data + (size_t)ch * (size_t)a.frames;
		if (std::all_of(s, s + a.frames, [](float v) { return v == 0.0f; }))
			continue;
		active |= 1u << ch;
		memcpy(b->data() + at, s, plane);
		at += plane;
	}
	uint8_t *p = PutHeader(b->data(), kAudio, a.timestamp, at - kHeader);
	p = Put<int32_t>(p, kCodecFpa1);
	p = Put<int32_t>(p, a.rate);
	p = Put<int32_t>(p, a.frames);
	p = Put<int32_t>(p, a.channels);
	p = Put<uint32_t>(p, active);
	Put<int32_t>(p, 0);
	for (const auto &c : list)
		if (c->Wants(kAudio))
			c->Queue(kAudio, b, at);
}

} // namespace Omt
