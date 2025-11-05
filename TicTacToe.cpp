#include <SFML/Graphics.hpp>
#include <random>
#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <optional>
#include <map>
#include <algorithm>

const int windowSize = 600;
const int cellSize = windowSize / 3;

// --- Stato delle celle ---
enum StatoCella { Vuota, Umano, Computer };
StatoCella griglia[9] = { Vuota };

// --- Struttura per le mosse AI ---
struct MossaAI {
    int casella = -1;
    int peso = -1;
};
MossaAI percorso[8];
int mossaCorrente = 0;

// --- Memoria persistente: map<pattern_string, count> ---
std::map<std::string, int> memoriaConteggi;

// --- RNG globale ---
std::random_device rd;
std::mt19937 gen(rd());

// --- Disegno ---
void drawAICircle(sf::RenderWindow& window, int cellIndex) {
    int row = cellIndex / 3;
    int col = cellIndex % 3;
    float centerX = col * cellSize + cellSize / 2.0f;
    float centerY = row * cellSize + cellSize / 2.0f;

    sf::CircleShape circle(cellSize / 4.0f);
    circle.setFillColor(sf::Color::Transparent);
    circle.setOutlineColor(sf::Color::Blue);
    circle.setOutlineThickness(4);
    circle.setOrigin({circle.getRadius(), circle.getRadius()});
    circle.setPosition({centerX, centerY});
    window.draw(circle);
}

void drawCroce(sf::RenderWindow& window, int cellIndex) {
    int row = cellIndex / 3;
    int col = cellIndex % 3;
    float centerX = col * cellSize + cellSize / 2.0f;
    float centerY = row * cellSize + cellSize / 2.0f;
    float size = cellSize / 4.0f;

    sf::RectangleShape line1(sf::Vector2f(size * 2, 4));
    line1.setFillColor(sf::Color::Red);
    line1.setOrigin({size, 2});
    line1.setPosition({centerX, centerY});
    line1.setRotation(sf::degrees(45));

    sf::RectangleShape line2 = line1;
    line2.setRotation(sf::degrees(-45));

    window.draw(line1);
    window.draw(line2);
}

// --- Utility logica ---
int controllaTris(const StatoCella g[9]) {
    static const int combinazioni[8][3] = {
        {0,1,2}, {3,4,5}, {6,7,8},
        {0,3,6}, {1,4,7}, {2,5,8},
        {0,4,8}, {2,4,6}
    };
    for (auto &combo : combinazioni) {
        if (g[combo[0]] != Vuota &&
            g[combo[0]] == g[combo[1]] &&
            g[combo[1]] == g[combo[2]]) {
            return g[combo[0]];
        }
    }
    return Vuota;
}

bool grigliaPiena(const StatoCella g[9]) {
    for (int i = 0; i < 9; ++i) if (g[i] == Vuota) return false;
    return true;
}

// --- Simmetrie e normalizzazione pattern ---
int idxRotate90(int idx) {
    int r = idx / 3, c = idx % 3;
    int nr = c, nc = 2 - r;
    return nr * 3 + nc;
}
int idxReflectH(int idx) {
    int r = idx / 3, c = idx % 3;
    int nc = 2 - c;
    return r * 3 + nc;
}

std::vector<std::vector<int>> generateSymmetries(const std::vector<int>& pattern) {
    std::vector<std::vector<int>> out;
    std::vector<int> rotMap(9);
    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i < 9; ++i) {
            int x = i;
            for (int k = 0; k < r; ++k) x = idxRotate90(x);
            rotMap[i] = x;
        }
        std::vector<int> rotated;
        rotated.reserve(pattern.size());
        for (int v : pattern) rotated.push_back(rotMap[v]);
        out.push_back(rotated);
        std::vector<int> refl;
        refl.reserve(pattern.size());
        for (int v : rotated) refl.push_back(idxReflectH(v));
        out.push_back(refl);
    }
    return out;
}

std::string canonicalPatternString(const std::vector<int>& pattern) {
    auto syms = generateSymmetries(pattern);
    std::string best;
    bool first = true;
    for (auto &p : syms) {
        std::ostringstream ss;
        for (size_t i = 0; i < p.size(); ++i) {
            if (i) ss << ",";
            ss << p[i];
        }
        std::string s = ss.str();
        if (first || s < best) { best = s; first = false; }
    }
    return best;
}

// --- Persistenza: memoria.txt format "p0,p1,p2:count" ---
void caricaMemoria() {
    memoriaConteggi.clear();
    std::ifstream file("memoria.txt");
    if (!file) return;
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        auto pos = line.find(':');
        if (pos == std::string::npos) continue;
        std::string pat = line.substr(0, pos);
        int cnt = 1;
        try { cnt = std::stoi(line.substr(pos+1)); } catch(...) { cnt = 1; }
        memoriaConteggi[pat] += cnt;
    }
}

void salvaOaggiornaMemoria(const std::vector<int>& pattern) {
    if (pattern.empty()) return;
    std::string key = canonicalPatternString(pattern);
    memoriaConteggi[key] += 1;
    std::ofstream file("memoria.txt", std::ios::trunc);
    if (!file) return;
    for (const auto &kv : memoriaConteggi) {
        file << kv.first << ":" << kv.second << "\n";
    }
}

// --- Reset utilitarie ---
void resetGriglia() { for (int i = 0; i < 9; ++i) griglia[i] = Vuota; }
void resetPercorso() { for (int i = 0; i < 8; ++i) { percorso[i].casella = -1; percorso[i].peso = -1; } mossaCorrente = 0; }

int primaMossaCasualeComputer() {
    std::uniform_int_distribution<> dis(0, 8);
    int idx;
    do { idx = dis(gen); } while (griglia[idx] != Vuota);
    griglia[idx] = Computer;
    percorso[0].casella = idx;
    percorso[0].peso = -1;
    mossaCorrente = 0;
    return idx;
}

std::vector<int> percorsoAIAsVector(int upto) {
    std::vector<int> out;
    for (int i = 0; i <= upto; ++i) {
        if (percorso[i].casella != -1) out.push_back(percorso[i].casella);
    }
    return out;
}

// --- SCELTA AI: valuta tutta la scacchiera libera (non solo adiacenti) ---
int scegliMossaAI(int /*ultimaMossaUmana*/) {
    // costruisci lista di tutte le celle libere
    std::vector<int> libere;
    for (int i = 0; i < 9; ++i) if (griglia[i] == Vuota) libere.push_back(i);
    if (libere.empty()) return -1;

    int bestChoice = -1;
    int bestCount = 0;

    int prefLen = mossaCorrente + 1;
    auto prefVec = percorsoAIAsVector(mossaCorrente);

    // prova a seguire i pattern: per ogni pattern (canonico) generiamo le sue simmetrie
    for (const auto &kv : memoriaConteggi) {
        // ricostruisci vector pattern dalla stringa canonica kv.first
        std::vector<int> pattern;
        std::stringstream ss(kv.first);
        std::string token;
        while (std::getline(ss, token, ',')) pattern.push_back(std::stoi(token));

        auto syms = generateSymmetries(pattern);
        for (auto &sym : syms) {
            if (prefLen > (int)sym.size()) continue;
            bool ok = true;
            for (int i = 0; i < prefLen; ++i) {
                if (i >= (int)prefVec.size() || sym[i] != prefVec[i]) { ok = false; break; }
            }
            if (!ok) continue;
            if (prefLen < (int)sym.size()) {
                int candidate = sym[prefLen];
                if (griglia[candidate] == Vuota) {
                    int cnt = kv.second;
                    if (cnt > bestCount) {
                        bestCount = cnt;
                        bestChoice = candidate;
                    }
                }
            }
        }
    }

    if (bestChoice != -1) return bestChoice;

    // altrimenti scegli casuale tra tutte le libere
    std::uniform_int_distribution<> dis2(0, (int)libere.size() - 1);
    return libere[dis2(gen)];
}

// --- Stato turni ---
bool turnoUmano = true;
int ultimaMossaUmana = -1;

// --- Loop principale ---
int main() {
    sf::RenderWindow window(sf::VideoMode(sf::Vector2u(windowSize, windowSize)), "Tris - RL (tutta la scacchiera)");
    window.setFramerateLimit(60);

    caricaMemoria();
    resetGriglia();
    resetPercorso();
    int aiCellIndex = primaMossaCasualeComputer();
    turnoUmano = true;
    ultimaMossaUmana = -1;

    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) { window.close(); }
            if (event->is<sf::Event::MouseButtonPressed>()) {
                if (turnoUmano) {
                    auto mousePos = sf::Mouse::getPosition(window);
                    int col = mousePos.x / cellSize;
                    int row = mousePos.y / cellSize;
                    int cellIndex = row * 3 + col;
                    if (cellIndex >= 0 && cellIndex < 9 && griglia[cellIndex] == Vuota) {
                        griglia[cellIndex] = Umano;
                        turnoUmano = false;
                        ultimaMossaUmana = cellIndex;
                    }
                }
            }
        }

        // risposta computer: ora valuta tutta la scacchiera libera
        if (!turnoUmano && ultimaMossaUmana != -1) {
            int scelta = scegliMossaAI(ultimaMossaUmana);
            if (scelta != -1) {
                griglia[scelta] = Computer;
                if (mossaCorrente + 1 < 8) {
                    percorso[++mossaCorrente].casella = scelta;
                    percorso[mossaCorrente].peso = -1;
                }
            }
            turnoUmano = true;
            ultimaMossaUmana = -1;
        }

        // controllo vittoria/pareggio
        int vincitore = controllaTris(griglia);
        bool pareggio = grigliaPiena(griglia);

        if (vincitore != Vuota || pareggio) {
                // imposta i pesi nel percorso (solo informativo)
                    for (int i = 0; i <= mossaCorrente; ++i) {
                                    if (vincitore == Computer) percorso[i].peso = 1;
                                    else percorso[i].peso = 0;
                    }

        // SALVA solo se il vincitore è il Computer (non per pareggio, non per vittoria umana)
            if (vincitore == Computer) {
                    std::vector<int> pat = percorsoAIAsVector(mossaCorrente);
                    if (!pat.empty()) {
                                salvaOaggiornaMemoria(pat);
                                std::cout << "[SALVATA VITTORIA AI] pattern: ";
                                for (size_t i = 0; i < pat.size(); ++i) {
                                            if (i) std::cout << ",";
                                                std::cout << pat[i];
                                }
                                std::cout << "\n";
                    }
                } else {
                        // Debug opzionale: stampa motivo per cui NON si salva
                        if (pareggio) std::cout << "[Nessun salvataggio] pareggio\n";
                        else std::cout << "[Nessun salvataggio] vittoria umana\n";
                }

    // reset partita e ricarica memoria
    resetGriglia();
    resetPercorso();
    caricaMemoria();
    int aiCellIndex = primaMossaCasualeComputer();
    turnoUmano = true;
    ultimaMossaUmana = -1;
}


        // rendering
        window.clear(sf::Color::White);
        for (int i = 1; i < 3; ++i) {
            sf::RectangleShape vLine(sf::Vector2f(4, windowSize));
            vLine.setPosition({i * cellSize - 2, 0});
            vLine.setFillColor(sf::Color::Black);
            window.draw(vLine);
            sf::RectangleShape hLine(sf::Vector2f(windowSize, 4));
            hLine.setPosition({0, i * cellSize - 2});
            hLine.setFillColor(sf::Color::Black);
            window.draw(hLine);
        }
        for (int i = 0; i < 9; ++i) {
            if (griglia[i] == Computer) drawAICircle(window, i);
            else if (griglia[i] == Umano) drawCroce(window, i);
        }
        window.display();
    }

    return 0;
}

