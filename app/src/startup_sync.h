#pragma once

// Decision de synchronisation du demarrage automatique Windows.
// L'etat reel (tache Planificateur + cle Run) prime sur le cache registre :
// un cache qui matche ne prouve rien si la tache a disparu du systeme.
bool StartupNeedsResync(bool cacheMatches, bool taskExists, bool taskCommandMatchesExe, bool runPresent,
                        bool desiredOn);

// Construit le XML de la tache de demarrage (LogonTrigger sans delai).
// Retourne faux si le buffer est trop petit.
bool BuildStartupTaskXml(const wchar_t* account, const wchar_t* exe, wchar_t* buf, int cap);

// Extrait la <Command> du <Exec> d'un XML de tache tel que rendu par
// schtasks /Query /XML, avec restitution des entites echappees.
// Retourne faux si la commande est absente.
bool ExtractTaskCommand(const wchar_t* xml, wchar_t* out, int cap);
