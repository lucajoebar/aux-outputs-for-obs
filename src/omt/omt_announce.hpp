#pragma once
// Annuncio in rete delle uscite OMT: DNS-SD (servizio _omt._tcp) oppure, se è impostato, il discovery
// server di OMT. Tutto avviene in un thread a parte: chi chiama non aspetta mai la rete.

#include <cstdint>
#include <string>

namespace Omt {

using LogFn = void (*)(bool warning, const std::string &text);

// Nome completo "COMPUTER (nome)", accorciato a 63 byte come richiede DNS-SD
std::string FullName(const std::string &name);

// Impostazioni comuni a tutti i programmi OMT (settings.xml nella cartella di OMT)
std::string Setting(const char *key);

// Le richieste vengono eseguite nell'ordine in cui arrivano
void Announce(const std::string &fullName, uint16_t port, LogFn log);
void Withdraw(const std::string &fullName, uint16_t port);
// Alla chiusura: aspetta che gli annunci siano stati ritirati, al massimo qualche secondo
void StopAnnouncing();

} // namespace Omt
