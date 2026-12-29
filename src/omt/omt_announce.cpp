#include "omt_announce.hpp"
#include "omt_socket.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windns.h>
#include <shlobj.h>
#elif defined(__APPLE__)
#include <dns_sd.h>
#include <pwd.h>
#else
#include <pwd.h>
#ifdef AUX_OMT_AVAHI
#include <avahi-client/client.h>
#include <avahi-client/publish.h>
#include <avahi-common/error.h>
#include <avahi-common/thread-watch.h>
#endif
#endif

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace Omt {

namespace {

constexpr size_t kMaxFullName = 63; // un'etichetta DNS
constexpr const char *kServiceType = "_omt._tcp";
constexpr const char *kDefaultServerPort = "6399";
constexpr auto kRetry = seconds(10);

#ifdef _WIN32
std::string Narrow(const std::wstring &w)
{
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
	return s;
}

std::wstring Wide(const std::string &s)
{
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring w((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
	return w;
}
#endif

// Come libomtnet: nome del computer in maiuscolo
std::string MachineName()
{
#ifdef _WIN32
	wchar_t buf[256];
	DWORD len = 256;
	if (!GetComputerNameExW(ComputerNamePhysicalDnsHostname, buf, &len))
		return "OBS";
	CharUpperBuffW(buf, len);
	return Narrow(std::wstring(buf, len));
#else
	char buf[256] = {};
	if (gethostname(buf, sizeof(buf) - 1) != 0 || !buf[0])
		return "OBS";
	std::string s = buf;
	for (char &c : s)
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 'a' + 'A');
	return s;
#endif
}

#ifdef _WIN32
std::wstring SettingsFile()
{
	std::wstring dir;
	PWSTR p = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &p)))
		dir = p;
	CoTaskMemFree(p);
	return dir + L"\\OMT\\settings.xml";
}
#else
std::string SettingsFile()
{
	const char *dir = getenv("OMT_STORAGE_PATH");
	if (dir && *dir)
		return std::string(dir) + "/settings.xml";
	const passwd *pw = getpwuid(getuid());
	return std::string(pw && pw->pw_dir ? pw->pw_dir : "") + "/.OMT/settings.xml";
}
#endif

// ---- un annuncio DNS-SD

#if defined(_WIN32)

// Le funzioni di Windows rispondono più tardi, da un loro thread
class Registration {
public:
	~Registration() { Remove(Clock::now() + seconds(2)); }

	template<class Stopping> bool Add(const std::string &name, uint16_t port, Stopping stopping, std::string &error)
	{
		std::wstring w = Wide(name);
		w.erase(std::remove(w.begin(), w.end(), L'.'), w.end()); // Windows non accetta punti nel nome
		const std::wstring full = w + L"._omt._tcp.local", host = Wide(MachineName()) + L".local";
		instance = DnsServiceConstructInstance(full.c_str(), host.c_str(), nullptr, nullptr, port, 0, 0, 0,
						       nullptr, nullptr);
		if (!instance) {
			error = "nome non valido";
			return false;
		}
		auto wait = std::make_shared<Wait>();
		DNS_SERVICE_REGISTER_REQUEST req = Request(wait);
		DNS_SERVICE_CANCEL cancel = {};
		const DWORD r = DnsServiceRegister(&req, &cancel);
		if (r != DNS_REQUEST_PENDING) {
			delete static_cast<std::shared_ptr<Wait> *>(req.pQueryContext);
			Free();
			error = "errore " + std::to_string(r);
			return false;
		}
		const auto end = Clock::now() + seconds(15);
		while (!wait->Done(milliseconds(100))) {
			if (stopping() || Clock::now() > end) {
				DnsServiceRegisterCancel(&cancel);
				Free();
				error = "nessuna risposta da Windows";
				return false;
			}
		}
		if (wait->status != ERROR_SUCCESS) {
			Free();
			error = "errore " + std::to_string(wait->status);
			return false;
		}
		if (wait->renamed) { // Windows cambia nome se esiste già: serve quello vero per toglierlo
			DnsServiceFreeInstance(instance);
			instance = wait->renamed;
			wait->renamed = nullptr;
		}
		return true;
	}

	void Remove(Clock::time_point deadline)
	{
		if (!instance)
			return;
		auto wait = std::make_shared<Wait>();
		DNS_SERVICE_REGISTER_REQUEST req = Request(wait);
		if (DnsServiceDeRegister(&req, nullptr) == DNS_REQUEST_PENDING) {
			while (!wait->Done(milliseconds(50)) && Clock::now() < deadline)
				;
		} else {
			delete static_cast<std::shared_ptr<Wait> *>(req.pQueryContext);
		}
		Free();
	}

private:
	struct Wait {
		std::mutex mtx;
		std::condition_variable cv;
		bool done = false;
		DWORD status = 0;
		PDNS_SERVICE_INSTANCE renamed = nullptr;
		~Wait()
		{
			if (renamed)
				DnsServiceFreeInstance(renamed);
		}
		bool Done(milliseconds t)
		{
			std::unique_lock<std::mutex> lock(mtx);
			return cv.wait_for(lock, t, [this]() { return done; });
		}
	};

	static VOID WINAPI Complete(DWORD status, PVOID context, PDNS_SERVICE_INSTANCE result)
	{
		// Il riferimento passa di qui: se nel frattempo nessuno aspetta più, si libera da solo
		std::unique_ptr<std::shared_ptr<Wait>> ref(static_cast<std::shared_ptr<Wait> *>(context));
		Wait &w = **ref;
		std::lock_guard<std::mutex> lock(w.mtx);
		w.status = status;
		w.renamed = result;
		w.done = true;
		w.cv.notify_all();
	}

	DNS_SERVICE_REGISTER_REQUEST Request(const std::shared_ptr<Wait> &wait) const
	{
		DNS_SERVICE_REGISTER_REQUEST r = {};
		r.Version = DNS_QUERY_REQUEST_VERSION1;
		r.pServiceInstance = instance;
		r.pRegisterCompletionCallback = Complete;
		r.pQueryContext = new std::shared_ptr<Wait>(wait);
		return r;
	}

	void Free()
	{
		if (instance)
			DnsServiceFreeInstance(instance);
		instance = nullptr;
	}

	PDNS_SERVICE_INSTANCE instance = nullptr;
};

#elif defined(__APPLE__)

class Registration {
public:
	~Registration() { Remove({}); }
	template<class Stopping> bool Add(const std::string &name, uint16_t port, Stopping, std::string &error)
	{
		const DNSServiceErrorType e = DNSServiceRegister(&ref, 0, 0, name.c_str(), kServiceType, nullptr,
								 nullptr, htons(port), 0, nullptr, nullptr, nullptr);
		if (e == kDNSServiceErr_NoError)
			return true;
		ref = nullptr;
		error = "errore " + std::to_string(e);
		return false;
	}
	void Remove(Clock::time_point)
	{
		if (ref)
			DNSServiceRefDeallocate(ref);
		ref = nullptr;
	}

private:
	DNSServiceRef ref = nullptr;
};

#elif defined(AUX_OMT_AVAHI)

class Registration {
public:
	~Registration() { Remove({}); }
	template<class Stopping> bool Add(const std::string &name, uint16_t port, Stopping, std::string &error)
	{
		int e = 0;
		poll = avahi_threaded_poll_new();
		if (poll)
			client = avahi_client_new(
				avahi_threaded_poll_get(poll), (AvahiClientFlags)0,
				[](AvahiClient *, AvahiClientState, void *) {}, nullptr, &e);
		AvahiEntryGroup *group =
			client ? avahi_entry_group_new(
					 client, [](AvahiEntryGroup *, AvahiEntryGroupState, void *) {}, nullptr)
			       : nullptr;
		if (group) {
			e = avahi_entry_group_add_service(group, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC,
							  (AvahiPublishFlags)0, name.c_str(), kServiceType, nullptr,
							  nullptr, port, nullptr);
			if (e == 0)
				e = avahi_entry_group_commit(group);
			if (e == 0 && avahi_threaded_poll_start(poll) == 0)
				return true;
		}
		error = avahi_strerror(e);
		Remove({});
		return false;
	}
	void Remove(Clock::time_point)
	{
		if (poll)
			avahi_threaded_poll_stop(poll);
		if (client)
			avahi_client_free(client); // libera anche il gruppo
		if (poll)
			avahi_threaded_poll_free(poll);
		client = nullptr;
		poll = nullptr;
	}

private:
	AvahiThreadedPoll *poll = nullptr;
	AvahiClient *client = nullptr;
};

#else

class Registration {
public:
	template<class Stopping> bool Add(const std::string &, uint16_t, Stopping, std::string &error)
	{
		error = "non supportato su questo sistema";
		return false;
	}
	void Remove(Clock::time_point) {}
};

#endif

// ---- discovery server di OMT: una connessione su cui si comunicano gli indirizzi

class DiscoveryServer {
public:
	explicit DiscoveryServer(const std::string &url)
	{
		std::string s = url;
		if (s.compare(0, 6, "omt://") == 0)
			s.erase(0, 6);
		s.erase(std::find(s.begin(), s.end(), '/'), s.end());
		port = kDefaultServerPort;
		const size_t bracket = s.find(']'); // [indirizzo IPv6]:porta
		const size_t colon = s.rfind(':');
		if (colon != std::string::npos &&
		    (bracket == std::string::npos ? s.find(':') == colon : colon > bracket)) {
			port = s.substr(colon + 1);
			s.erase(colon);
		}
		if (bracket != std::string::npos && s[0] == '[')
			s = s.substr(1, bracket - 1);
		host = s;
	}
	~DiscoveryServer() { Disconnect(); }

	bool Connected() const { return sock != kNoSocket; }

	bool Connect()
	{
		addrinfo hints = {}, *list = nullptr;
		hints.ai_socktype = SOCK_STREAM;
		if (!StartSockets() || getaddrinfo(host.c_str(), port.c_str(), &hints, &list) != 0)
			return false;
		for (const addrinfo *a = list; a && sock == kNoSocket; a = a->ai_next) {
			const Socket s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
			if (s == kNoSocket)
				continue;
			PrepareSocket(s);
			::connect(s, a->ai_addr, (socklen_t)a->ai_addrlen);
			int e = 1;
			socklen_t len = sizeof(e);
			if (PollOne(s, POLLOUT, 2000) > 0 &&
			    getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&e), &len) == 0 && e == 0) {
				SetOption(s, SOL_SOCKET, SO_KEEPALIVE, 1);
				sock = s;
			} else {
				CloseSocket(s);
			}
		}
		freeaddrinfo(list);
		return Connected();
	}

	void Disconnect()
	{
		if (sock != kNoSocket)
			CloseSocket(sock);
		sock = kNoSocket;
	}

	// Quello che il server manda (le sorgenti degli altri) qui non serve; serve sapere se c'è ancora
	void CheckAlive()
	{
		uint8_t buf[4096];
		long n;
		while (Connected() && (n = ReceiveSome(sock, buf, sizeof(buf))) != 0)
			if (n < 0)
				Disconnect();
	}

	void Send(const std::string &name, uint16_t p, bool removed)
	{
		std::string esc;
		for (const char c : name)
			esc += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : std::string(1, c);
		const std::string xml = "<OMTAddress><Name>" + esc + "</Name><Port>" + std::to_string(p) + "</Port>" +
					(removed ? "<Removed>True</Removed>" : "") + "<Addresses /></OMTAddress>";
		std::vector<uint8_t> b(16 + xml.size() + 1, 0);
		b[0] = 1; // versione
		b[1] = 1; // metadati
		const int32_t len = (int32_t)xml.size() + 1;
		memcpy(b.data() + 12, &len, sizeof(len));
		memcpy(b.data() + 16, xml.data(), xml.size());
		const auto deadline = Clock::now() + seconds(2);
		for (size_t at = 0; Connected() && at < b.size();) {
			const long n = SendSome(sock, b.data() + at, b.size() - at);
			if (n < 0 || Clock::now() > deadline)
				Disconnect();
			else if (n == 0)
				PollOne(sock, POLLOUT, 100);
			else
				at += (size_t)n;
		}
	}

private:
	std::string host, port;
	Socket sock = kNoSocket;
};

// ---- il thread che tiene gli annunci allineati alle uscite accese

class Announcer {
public:
	explicit Announcer(LogFn l) : log(l), thread(&Announcer::Loop, this) {}
	~Announcer()
	{
		{
			std::lock_guard<std::mutex> lock(mtx);
			stop = true;
			wanted.clear();
		}
		cv.notify_all();
		thread.join();
	}

	void Set(const std::string &name, uint16_t port, bool on)
	{
		{
			std::lock_guard<std::mutex> lock(mtx);
			if (on)
				wanted.insert({name, port});
			else
				wanted.erase({name, port});
			dirty = true;
		}
		cv.notify_all();
	}

private:
	using Key = std::pair<std::string, uint16_t>;

	bool Stopping()
	{
		std::lock_guard<std::mutex> lock(mtx);
		return stop;
	}

	void Loop()
	{
		const std::string url = Setting("DiscoveryServer");
		if (!url.empty()) {
			server = std::make_unique<DiscoveryServer>(url);
			if (log)
				log(false, "OMT: annuncio tramite il discovery server " + url);
		}
		for (;;) {
			std::set<Key> now;
			bool ending;
			{
				std::unique_lock<std::mutex> lock(mtx);
				cv.wait_for(lock, seconds(server ? 1 : 10), [this]() { return stop || dirty; });
				dirty = false;
				now = wanted;
				ending = stop;
			}
			if (server)
				UpdateServer(now, ending);
			else
				UpdateDns(now);
			if (ending)
				return;
		}
	}

	void UpdateDns(const std::set<Key> &now)
	{
		const auto deadline = Clock::now() + seconds(3);
		for (auto it = active.begin(); it != active.end();) {
			if (now.count(it->first)) {
				++it;
			} else {
				it->second->Remove(deadline);
				it = active.erase(it);
			}
		}
		for (auto it = failed.begin(); it != failed.end();)
			it = now.count(it->first) ? std::next(it) : failed.erase(it);
		for (const Key &k : now) {
			if (active.count(k))
				continue;
			const auto f = failed.find(k);
			if (f != failed.end() && Clock::now() < f->second)
				continue;
			auto r = std::make_unique<Registration>();
			std::string error;
			if (r->Add(k.first, k.second, [this]() { return Stopping(); }, error)) {
				active[k] = std::move(r);
				failed.erase(k);
			} else if (!Stopping()) {
				if (f == failed.end() && log)
					log(true, "OMT: impossibile annunciare in rete \"" + k.first + "\" (" + error +
							  "); si riprova ogni 10 secondi");
				failed[k] = Clock::now() + kRetry;
			}
		}
	}

	void UpdateServer(const std::set<Key> &now, bool ending)
	{
		if (server->Connected())
			server->CheckAlive();
		if (!server->Connected()) {
			sent.clear();
			if (now.empty() || ending || Clock::now() < nextConnect)
				return;
			nextConnect = Clock::now() + seconds(5);
			const bool ok = server->Connect();
			if (log && ok != serverOk)
				log(!ok, ok ? "OMT: collegato al discovery server"
					    : "OMT: discovery server non raggiungibile, si riprova");
			serverOk = ok;
			if (!ok)
				return;
		}
		for (const Key &k : sent)
			if (!now.count(k))
				server->Send(k.first, k.second, true);
		for (const Key &k : now)
			if (!sent.count(k))
				server->Send(k.first, k.second, false);
		sent = now;
	}

	const LogFn log;
	std::mutex mtx;
	std::condition_variable cv;
	bool stop = false, dirty = false;
	std::set<Key> wanted;

	// Solo il thread
	std::map<Key, std::unique_ptr<Registration>> active;
	std::map<Key, Clock::time_point> failed;
	std::unique_ptr<DiscoveryServer> server;
	std::set<Key> sent;
	bool serverOk = true;
	Clock::time_point nextConnect{};
	std::thread thread; // per ultimo: parte quando il resto è pronto
};

std::mutex g_mtx;
std::unique_ptr<Announcer> g_announcer;

} // namespace

std::string FullName(const std::string &name)
{
	// Non spezza un carattere UTF-8 e non lascia spazi in fondo
	auto shorten = [](std::string &s, size_t len) {
		if (s.size() <= len)
			return;
		while (len > 0 && ((unsigned char)s[len] & 0xC0) == 0x80)
			len--;
		s.resize(len);
		s.erase(s.find_last_not_of(' ') + 1);
	};
	const size_t room = kMaxFullName - 3; // " (" e ")"
	std::string machine = MachineName(), n = name;
	// Si accorcia il nome dell'uscita; quello del computer solo se da solo occuperebbe quasi tutto
	shorten(machine, room - std::min<size_t>(n.size(), 24));
	shorten(n, room - machine.size());
	return machine + " (" + n + ")";
}

std::string Setting(const char *key)
{
	std::ifstream f(SettingsFile().c_str(), std::ios::binary);
	const std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	const std::string open = std::string("<") + key + ">", close = std::string("</") + key + ">";
	const size_t a = s.find(open);
	const size_t b = a == std::string::npos ? a : s.find(close, a);
	if (b == std::string::npos)
		return std::string();
	std::string v = s.substr(a + open.size(), b - a - open.size());
	v.erase(0, v.find_first_not_of(" \t\r\n"));
	v.erase(v.find_last_not_of(" \t\r\n") + 1);
	return v;
}

void Announce(const std::string &fullName, uint16_t port, LogFn log)
{
	std::lock_guard<std::mutex> lock(g_mtx);
	if (!g_announcer)
		g_announcer = std::make_unique<Announcer>(log);
	g_announcer->Set(fullName, port, true);
}

void Withdraw(const std::string &fullName, uint16_t port)
{
	std::lock_guard<std::mutex> lock(g_mtx);
	if (g_announcer)
		g_announcer->Set(fullName, port, false);
}

void StopAnnouncing()
{
	std::unique_ptr<Announcer> a;
	{
		std::lock_guard<std::mutex> lock(g_mtx);
		a = std::move(g_announcer);
	}
}

} // namespace Omt
