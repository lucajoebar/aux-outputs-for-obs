#pragma once
// Mittente OMT (Open Media Transport, protocollo 1.0) in C++: ascolta su una porta TCP, comprime il
// video con il codec VMX compilato nel plugin (src/omt/vmx) e invia a chi si collega.
//
// Non usa libomt né libvmx: libomt contiene un runtime .NET, che nel processo di OBS si troverebbe
// accanto a quello del plugin OMT ufficiale. Non dipende da OBS né da Qt (prove: tests/omt_selftest.cpp).

#include "omt_announce.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace Omt {

// Il processore ha le istruzioni richieste dal codec (AVX2 su Intel e AMD)
bool Supported();

struct VideoFrame {
	const uint8_t *data = nullptr; // BGRA, il canale alfa viene ignorato
	int cx = 0, cy = 0, linesize = 0;
	int fpsNum = 30, fpsDen = 1;
	bool bt601 = false;
	int64_t timestamp = 0; // unità da 100 ns
};

struct AudioPacket {
	const float *data = nullptr; // planare: canale 0, poi canale 1…
	int frames = 0, channels = 0, rate = 0;
	int64_t timestamp = 0;
};

class Sender {
public:
	// nullptr se non c'è una porta libera; error dice perché
	static std::unique_ptr<Sender> Create(const std::string &name, LogFn log, std::string &error);
	~Sender();
	Sender(const Sender &) = delete;
	Sender &operator=(const Sender &) = delete;

	int Port() const;
	// Connessioni aperte: un ricevitore di solito ne apre due, una per il video e una per l'audio
	int Connections() const;

	// Da un solo thread alla volta. Comprimono e accodano: la rete non le blocca. Un ricevitore lento
	// perde frame senza rallentare gli altri.
	void SendVideo(const VideoFrame &f);
	void SendAudio(const AudioPacket &a);

private:
	struct Impl;
	explicit Sender(std::unique_ptr<Impl> i);
	std::unique_ptr<Impl> impl;
};

} // namespace Omt
