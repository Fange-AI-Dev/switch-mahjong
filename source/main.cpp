#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(__APPLE__)
#define __SWITCH__ 1
#include <switch.h>
#endif
#if defined(__ANDROID__) || defined(__APPLE__)
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <stdexcept>
#include <cmath>
#include <functional>

std::string getAssetPath(const std::string& rel) {
#ifdef __SWITCH__
    return "romfs:/" + rel;
#elif defined(__ANDROID__)
    return rel;
#else
    return "romfs/" + rel;
#endif
}

std::string getSavePath(const std::string& filename) {
#ifdef __SWITCH__
    return "sdmc:/" + filename;
#elif defined(__ANDROID__)
    static std::string base = "";
    if (base.empty()) {
        const char* p = SDL_AndroidGetInternalStoragePath();
        if (p && p[0] != '\0') {
            base = std::string(p) + "/";
        } else {
            char* pref = SDL_GetPrefPath("TonightNoWin", "Mahjong");
            if (pref) { base = pref; SDL_free(pref); }
            else base = "./";
        }
    }
    return base + filename;
#else
    static std::string base = "";
    if (base.empty()) {
        char* p = SDL_GetPrefPath("TonightNoWin", "Mahjong");
        if (p) { base = p; SDL_free(p); }
        else base = "./";
    }
    return base + filename;
#endif
}

struct Tile {
    int suit;
    int val;
    std::string label;
    int huBySeat = -1;
    bool operator==(const Tile& o) const { return suit == o.suit && val == o.val; }
    bool operator<(const Tile& o) const { return (suit != o.suit) ? (suit < o.suit) : (val < o.val); }
};

struct Meld {
    int type; // 0:吃 1:碰 2:明杠/加杠 3:暗杠
    std::vector<Tile> tiles;
};

struct AIPlayer {
    int charId = 0; // 对应资源前缀 ai0 ~ ai5
    std::string name;
    std::string bubble;
    int score;
    std::vector<Tile> hand;
    std::vector<Meld> melds;
    std::vector<std::string> lines;
    std::string huLine;
    std::string loseLine;
    std::string chiLine;
    std::string pengLine;
    std::string gangLine;
    std::string knockLine;
    std::string tauntReplyLine;
    std::vector<Mix_Chunk*> lineVoices;
    Mix_Chunk* huVoice = nullptr;
    Mix_Chunk* loseVoice = nullptr;
    Mix_Chunk* chiVoice = nullptr;
    Mix_Chunk* pengVoice = nullptr;
    Mix_Chunk* gangVoice = nullptr;
    Mix_Chunk* knockVoice = nullptr;
    Mix_Chunk* tileVoices[4][10] = {};
};

struct WinResult {
    int winnerSeat;
    std::string title;
    std::string details;
    std::vector<int> scoreDeltas;
    std::vector<Tile> horseTiles;
    int hitHorseCount = 0;
};
std::vector<Mix_Music*> gBgmList;
int gCurrentBgm = -1;
Mix_Chunk* gSfxPlay = nullptr;
Mix_Chunk* gSfxChi = nullptr;
Mix_Chunk* gSfxPeng = nullptr;
Mix_Chunk* gSfxGang = nullptr;
Mix_Chunk* gSfxHu = nullptr;
Mix_Chunk* gSfxTaunt = nullptr;
Mix_Chunk* gSfxRiichi = nullptr;
Mix_Chunk* gSfxKnock = nullptr;
Mix_Chunk* gSfxBuhua = nullptr;
Mix_Chunk* gPlayerChi = nullptr;
Mix_Chunk* gPlayerPeng = nullptr;
Mix_Chunk* gPlayerGang = nullptr;
Mix_Chunk* gPlayerHu = nullptr;

bool gAudioReady = false;
TTF_Font* gGlTileFontHand = nullptr;
TTF_Font* gGlTileFontBake = nullptr;
TTF_Font* gFallbackBig = nullptr;
TTF_Font* gFallbackSmall = nullptr;
TTF_Font* gFallbackTag = nullptr;
int gVolBgm = 45;
int gVolVoice = 100;
int gVolSfx = 80;
int gThemeMode = 1;     // 0=经典翠绿, 1=新中式紫檀玉璧(默认高定主题)
int gPlayerGender = 0;  // 0=男侠(玉扳指玄金袖), 1=女侠(翡翠镯樱粉甲)
int gPlaySpeedMode = 1;
int gEnableDiscardHint = 1; // 0=长辈慢速(2.3s), 1=标准从容(1.5s), 2=极速出牌(0.9s)

void loadVolumeConfig() {
    FILE* f = fopen(getSavePath("mahjong_cfg.txt").c_str(), "r");
    if (f) {
        char lineBuf[128] = {0};
        if (fgets(lineBuf, sizeof(lineBuf), f)) {
            int b = 30, v = 100, s = 80, th = 1, gd = 0, sp = 1, dh = 1;
            int n = sscanf(lineBuf, "%d %d %d %d %d %d %d", &b, &v, &s, &th, &gd, &sp, &dh);
        if (n >= 3) {
            gVolBgm = std::max(0, std::min(100, b));
            gVolVoice = std::max(0, std::min(100, v));
            gVolSfx = std::max(0, std::min(100, s));
        }
        if (n >= 4) gThemeMode = (th == 1) ? 1 : 0;
        if (n >= 5) gPlayerGender = (gd == 1) ? 1 : 0;
        if (n >= 6) gPlaySpeedMode = std::max(0, std::min(2, sp));
        if (n >= 7) gEnableDiscardHint = (dh == 0) ? 0 : 1;
        }
        fclose(f);
    }
}

void saveVolumeConfig() {
    FILE* f = fopen(getSavePath("mahjong_cfg.txt").c_str(), "w");
    if (f) {
        fprintf(f, "%d %d %d %d %d %d %d\n", gVolBgm, gVolVoice, gVolSfx, gThemeMode, gPlayerGender, gPlaySpeedMode, gEnableDiscardHint);
        fclose(f);
    }
}

struct ModeRecord {
    int score = 30000;
    int ai0 = 30000;
    int ai1 = 30000;
    int ai2 = 30000;
    int round = 1;
    int streak = 0;
    int wins = 0;
    int losses = 0;
    int c0 = -1;
    int c1 = -1;
    int c2 = -1;
};
ModeRecord gModeSaves[12];

void loadModeRecords() {
    FILE* f = fopen(getSavePath("mahjong_modes_save.txt").c_str(), "r");
    if (!f) return;
    char line[256] = {0};
    while (fgets(line, sizeof(line), f)) {
        int idx = 0, sc = 30000, a0 = 30000, a1 = 30000, a2 = 30000, rd = 1, st = 0, w = 0, l = 0, c0 = -1, c1 = -1, c2 = -1;
        if (sscanf(line, "%d %d %d %d %d %d %d %d %d %d %d %d", &idx, &sc, &a0, &a1, &a2, &rd, &st, &w, &l, &c0, &c1, &c2) == 12) {
            if (idx >= 0 && idx < 12) gModeSaves[idx] = {sc, a0, a1, a2, std::max(1, rd), std::max(0, st), std::max(0, w), std::max(0, l), c0, c1, c2};
        } else if (sscanf(line, "%d %d %d %d %d %d %d %d %d", &idx, &sc, &a0, &a1, &a2, &rd, &st, &w, &l) == 9) {
            if (idx >= 0 && idx < 12) gModeSaves[idx] = {sc, a0, a1, a2, std::max(1, rd), std::max(0, st), std::max(0, w), std::max(0, l), -1, -1, -1};
        } else if (sscanf(line, "%d %d %d %d %d %d", &idx, &sc, &rd, &st, &w, &l) == 6) {
            if (idx >= 0 && idx < 12) gModeSaves[idx] = {sc, 30000, 30000, 30000, std::max(1, rd), std::max(0, st), std::max(0, w), std::max(0, l), -1, -1, -1};
        }
    }
    fclose(f);
}

void saveModeRecords() {
    FILE* f = fopen(getSavePath("mahjong_modes_save.txt").c_str(), "w");
    if (!f) return;
    for (int i = 0; i < 12; ++i) {
        fprintf(f, "%d %d %d %d %d %d %d %d %d %d %d %d\n", i, gModeSaves[i].score, gModeSaves[i].ai0, gModeSaves[i].ai1, gModeSaves[i].ai2, gModeSaves[i].round, gModeSaves[i].streak, gModeSaves[i].wins, gModeSaves[i].losses, gModeSaves[i].c0, gModeSaves[i].c1, gModeSaves[i].c2);
    }
    fclose(f);
}

void applyBgmVolume() {
    if (!gAudioReady) return;
    if (gVolBgm <= 0) {
        Mix_VolumeMusic(0);
        return;
    }
    int scaled = std::max(1, (gVolBgm * 64) / 100);
    Mix_VolumeMusic(scaled);
}

void playRandomBgm() {
if (!gAudioReady || gBgmList.empty()) return;
    if (gBgmList.empty()) return;
    int nextIdx = std::rand() % (int)gBgmList.size();
    if (gBgmList.size() > 1 && nextIdx == gCurrentBgm) nextIdx = (nextIdx + 1) % (int)gBgmList.size();
    gCurrentBgm = nextIdx;
    applyBgmVolume();
    Mix_PlayMusic(gBgmList.at(gCurrentBgm), 1);
}

void playSfx(Mix_Chunk* sfx, Mix_Chunk* fallback = nullptr) {
    if (!gAudioReady) return;
    Mix_Chunk* target = sfx ? sfx : fallback;
    if (target) {
        Mix_VolumeChunk(target, (gVolSfx * MIX_MAX_VOLUME) / 100);
        Mix_PlayChannel(-1, target, 0);
    }
}

void playVoice(Mix_Chunk* voice, Mix_Chunk* fallback = nullptr, bool interrupt = true) {
    if (!gAudioReady) return;
    Mix_Chunk* target = voice ? voice : fallback;
    if (target) {
        if (!interrupt && Mix_Playing(0)) return;
        Mix_HaltChannel(0);
        Mix_VolumeChunk(target, (gVolVoice * MIX_MAX_VOLUME) / 100);
        Mix_PlayChannel(0, target, 0);
    }
}

std::string makeTileLabel(int suit, int val) {
    std::vector<std::string> zNames = {"东", "南", "西", "北", "中", "发", "白"};
    std::vector<std::string> fNames = {"春", "夏", "秋", "冬", "梅", "兰", "竹", "菊"};
    if (suit == 0) return std::to_string(val) + "万";
    if (suit == 1) return std::to_string(val) + "筒";
    if (suit == 2) return std::to_string(val) + "条";
    if (suit == 4) return fNames.at(std::max(0, std::min(7, val - 1)));
    return zNames.at(val - 1);
}

Tile getNextDoraTile(const Tile& ind) {
    if (ind.suit < 3) {
        int nv = (ind.val % 9) + 1;
        return {ind.suit, nv, makeTileLabel(ind.suit, nv)};
    } else if (ind.val <= 4) {
        int nv = (ind.val % 4) + 1;
        return {3, nv, makeTileLabel(3, nv)};
    } else {
        int nv = ((ind.val - 5 + 1) % 3) + 5;
        return {3, nv, makeTileLabel(3, nv)};
    }
}

std::vector<Tile> buildWall(int wallType = 0) {
    std::vector<Tile> deck;
    for (int s = 0; s < 3; ++s) {
        for (int v = 1; v <= 9; ++v) {
            for (int c = 0; c < 4; ++c) deck.push_back({s, v, makeTileLabel(s, v)});
        }
    }
    if (wallType == 0) {
        for (int v = 1; v <= 7; ++v) {
            for (int c = 0; c < 4; ++c) deck.push_back({3, v, makeTileLabel(3, v)});
        }
    } else if (wallType == 2) {
        for (int c = 0; c < 4; ++c) deck.push_back({3, 5, makeTileLabel(3, 5)});
    } else if (wallType == 3) {
        for (int v = 1; v <= 7; ++v) {
            for (int c = 0; c < 4; ++c) deck.push_back({3, v, makeTileLabel(3, v)});
        }
        for (int f = 1; f <= 8; ++f) {
            deck.push_back({4, f, makeTileLabel(4, f)});
        }
    }
    std::random_device rd;
    uint64_t seed = ((uint64_t)rd() << 32) ^ (uint64_t)rd() ^ (uint64_t)std::time(nullptr);
#ifdef __SWITCH__
    u64 hwRand = 0; randomGet(&hwRand, sizeof(hwRand));
    seed ^= svcGetSystemTick() ^ hwRand;
#endif
    static std::mt19937_64 g(seed);
    std::shuffle(deck.begin(), deck.end(), g);
    return deck;
}
int getMapVal(const std::map<int, int>& m, int key) {
    auto it = m.find(key);
    return (it != m.end()) ? it->second : 0;
}

bool solveMelds(std::map<int, int>& cnt, bool allowChow) {
    int firstKey = -1;
    for (auto& kv : cnt) {
        if (kv.second > 0) { firstKey = kv.first; break; }
    }
    if (firstKey == -1) return true;

    if (cnt.at(firstKey) >= 3) {
        cnt.at(firstKey) -= 3;
        if (solveMelds(cnt, allowChow)) return true;
        cnt.at(firstKey) += 3;
    }
    if (allowChow) {
        int suit = firstKey / 100;
        int val = firstKey % 100;
        if (suit < 3 && val <= 7) {
            int k2 = suit * 100 + (val + 1);
            int k3 = suit * 100 + (val + 2);
            if (getMapVal(cnt, k2) > 0 && getMapVal(cnt, k3) > 0) {
                cnt.at(firstKey)--; cnt.at(k2)--; cnt.at(k3)--;
                if (solveMelds(cnt, allowChow)) return true;
                cnt.at(firstKey)++; cnt.at(k2)++; cnt.at(k3)++;
            }
        }
    }
    return false;
}

bool isSevenPairs(const std::vector<Tile>& tiles) {
    if (tiles.size() != 14) return false;
    std::map<int, int> cnt;
    for (const auto& t : tiles) cnt[t.suit * 100 + t.val]++;
    if (cnt.size() != 7) return false;
    for (const auto& kv : cnt) if (kv.second != 2) return false;
    return true;
}

bool canWinShape(const std::vector<Tile>& tiles, bool isRiichiMode, bool allowChow = true) {
    if (isRiichiMode && allowChow && isSevenPairs(tiles)) return true;
    if (tiles.size() < 2 || tiles.size() % 3 != 2) return false;
    std::map<int, int> cnt;
    for (const auto& t : tiles) cnt[t.suit * 100 + t.val]++;
    for (auto& kv : cnt) {
        if (kv.second >= 2) {
            kv.second -= 2;
            if (solveMelds(cnt, allowChow)) return true;
            kv.second += 2;
        }
    }
    return false;
}
bool solveMeldsWithLaizi(std::map<int, int>& cnt, int laizi) {
    int firstKey = -1;
    for (auto& kv : cnt) {
        if (kv.second > 0) { firstKey = kv.first; break; }
    }
    if (firstKey == -1) return (laizi % 3 == 0);

    int c = cnt.at(firstKey);
    for (int use = 1; use <= std::min(c, 3); ++use) {
        int need = 3 - use;
        if (laizi >= need) {
            cnt.at(firstKey) -= use;
            if (solveMeldsWithLaizi(cnt, laizi - need)) return true;
            cnt.at(firstKey) += use;
        }
    }
    int suit = firstKey / 100;
    int val = firstKey % 100;
    if (suit < 3) {
        for (int startV = std::max(1, val - 2); startV <= std::min(7, val); ++startV) {
            int k[3] = {suit * 100 + startV, suit * 100 + startV + 1, suit * 100 + startV + 2};
            int need = 0;
            bool used[3] = {false, false, false};
            for (int i = 0; i < 3; ++i) {
                if (getMapVal(cnt, k[i]) > 0) used[i] = true;
                else need++;
            }
            if (laizi >= need) {
                for (int i = 0; i < 3; ++i) if (used[i]) cnt.at(k[i])--;
                if (solveMeldsWithLaizi(cnt, laizi - need)) return true;
                for (int i = 0; i < 3; ++i) if (used[i]) cnt.at(k[i])++;
            }
        }
    }
    return false;
}

bool canWinWithDualLaizi(const std::vector<Tile>& tiles, int s1, int v1, int s2, int v2) {
    if (tiles.size() < 2 || tiles.size() % 3 != 2) return false;
    int laizi = 0;
    std::map<int, int> cnt;
    for (const auto& t : tiles) {
        if ((t.suit == s1 && t.val == v1) || (t.suit == s2 && t.val == v2)) laizi++;
        else cnt[t.suit * 100 + t.val]++;
    }
    if (laizi >= 4) return true;
    if (tiles.size() == 14) {
        int oddCnt = 0;
        for (const auto& kv : cnt) if (kv.second % 2 != 0) oddCnt++;
        if (laizi >= oddCnt) return true;
        // 十三烂检测 (任意两张同花色牌点数差 >= 3，字牌不重复)
        bool thirteenOk = true;
        std::vector<int> sVals[3];
        for (const auto& kv : cnt) {
            if (kv.second > 1) { thirteenOk = false; break; }
            int s = kv.first / 100, v = kv.first % 100;
            if (s < 3) sVals[s].push_back(v);
        }
        if (thirteenOk) {
            for (int s = 0; s < 3; ++s) {
                std::sort(sVals[s].begin(), sVals[s].end());
                for (size_t k = 1; k < sVals[s].size(); ++k) {
                    if (sVals[s][k] - sVals[s][k - 1] < 3) { thirteenOk = false; break; }
                }
                if (!thirteenOk) break;
            }
        }
        if (thirteenOk) return true;
    }
    if (laizi >= 2 && solveMeldsWithLaizi(cnt, laizi - 2)) return true;
    for (auto& kv : cnt) {
        if (kv.second >= 2) {
            kv.second -= 2;
            if (solveMeldsWithLaizi(cnt, laizi)) return true;
            kv.second += 2;
        } else if (kv.second == 1 && laizi >= 1) {
            kv.second -= 1;
            if (solveMeldsWithLaizi(cnt, laizi - 1)) return true;
            kv.second += 1;
        }
    }
    return false;
}

bool canWinWithLaizi(const std::vector<Tile>& tiles, int laiziSuit, int laiziVal) {
    if (tiles.size() < 2 || tiles.size() % 3 != 2) return false;
    int laizi = 0;
    std::map<int, int> cnt;
    for (const auto& t : tiles) {
        if (t.suit == laiziSuit && t.val == laiziVal) laizi++;
        else cnt[t.suit * 100 + t.val]++;
    }
    if (laizi == 4) return true;

    if (tiles.size() == 14) {
        int oddCnt = 0;
        for (const auto& kv : cnt) if (kv.second % 2 != 0) oddCnt++;
        if (laizi >= oddCnt) return true;
    }

    if (laizi >= 2 && solveMeldsWithLaizi(cnt, laizi - 2)) return true;
    for (auto& kv : cnt) {
        if (kv.second >= 2) {
            kv.second -= 2;
            if (solveMeldsWithLaizi(cnt, laizi)) return true;
            kv.second += 2;
        } else if (kv.second == 1 && laizi >= 1) {
            kv.second -= 1;
            if (solveMeldsWithLaizi(cnt, laizi - 1)) return true;
            kv.second += 1;
        }
    }
    return false;
}

void analyzeTraits(const std::vector<Tile>& hand, const std::vector<Meld>& melds,
                   bool& hasDragon, bool& isTanyao, bool& isFlush, bool& isHalfFlush) {
    std::map<int, int> cnt;
    std::vector<bool> suitUsed = {false, false, false, false};
    isTanyao = true;
    for (const auto& t : hand) {
        cnt[t.suit * 100 + t.val]++;
        suitUsed.at(t.suit) = true;
        if (t.suit == 3 || t.val == 1 || t.val == 9) isTanyao = false;
    }
    for (const auto& m : melds) {
        for (const auto& t : m.tiles) {
            cnt[t.suit * 100 + t.val]++;
            suitUsed.at(t.suit) = true;
            if (t.suit == 3 || t.val == 1 || t.val == 9) isTanyao = false;
        }
    }
    hasDragon = (getMapVal(cnt, 305) >= 3 || getMapVal(cnt, 306) >= 3 || getMapVal(cnt, 307) >= 3);
    int numSuits = (suitUsed.at(0) ? 1 : 0) + (suitUsed.at(1) ? 1 : 0) + (suitUsed.at(2) ? 1 : 0);
    isFlush = (numSuits == 1 && !suitUsed.at(3));
    isHalfFlush = (numSuits == 1 && suitUsed.at(3));
}
bool hasTileVal(const std::vector<Tile>& hand, int suit, int val) {
    for (const auto& x : hand) if (x.suit == suit && x.val == val) return true;
    return false;
}

WinResult evaluateWinFull(int winnerSeat, const std::string& winnerName, const std::vector<Tile>& hand, const std::vector<Meld>& melds,
                          int gameMode, bool isSelfDraw, bool isGangBloom, bool declaredRiichi, bool isIppatsu,
                          const Tile& doraTile, int loserSeat, int streakCount, std::vector<Tile>& wall) {
    WinResult res;
    res.winnerSeat = winnerSeat;
    res.scoreDeltas = {0, 0, 0, 0};

    bool menQing = true, hasChowMeld = false;
    for (const auto& m : melds) {
        if (m.type != 3) menQing = false;
        if (m.type == 0) hasChowMeld = true;
    }
    bool hasDragon = false, isTanyao = false, isFlush = false, isHalfFlush = false;
    analyzeTraits(hand, melds, hasDragon, isTanyao, isFlush, isHalfFlush);
    bool isToitoi = (!hasChowMeld && canWinShape(hand, false, false));
    bool isChiitoi = ((gameMode == 1 || gameMode == 3 || gameMode == 4 || gameMode == 5) && melds.empty() && isSevenPairs(hand));

    if (gameMode == 0) {
        int tai = 1;
        std::string desc = "底台(1台)";
        if (streakCount > 0) {
            int st = streakCount * 2 + 1;
            tai += st;
            desc += " + 连庄(" + std::to_string(st) + "台)";
        }
        if (menQing) { tai += 1; desc += " + 门清(1台)"; }
        if (isSelfDraw) {
            tai += 1; desc += " + 自摸(1台)";
            if (isGangBloom) { tai += 2; desc += " + 杠上开花(2台)"; }
        }
        if (hasDragon) { tai += 1; desc += " + 三元刻(1台)"; }
        if (isToitoi) { tai += 4; desc += " + 碰碰胡(4台)"; }
        if (isFlush) { tai += 8; desc += " + 清一色(8台)"; }
        else if (isHalfFlush) { tai += 4; desc += " + 混一色(4台)"; }

        int unit = 300 + tai * 200;
        if (isSelfDraw) {
            res.title = "(台麻) " + winnerName + " 自摸胡牌！共 " + std::to_string(tai) + " 台";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -unit;
            res.scoreDeltas.at(winnerSeat) = unit * 3;
        } else {
            int pay = unit * 2;
            res.title = "(台麻) " + winnerName + " 点炮胡牌！共 " + std::to_string(tai) + " 台";
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：基数(300+" + std::to_string(tai) + "台×200)=" + std::to_string(unit) + (isSelfDraw ? "×3家" : "×2(点炮)");
    } else if (gameMode == 1) {
        int han = 0;
        std::string desc = "";
        auto addYaku = [&](const std::string& yName, int h) {
            if (!desc.empty()) desc += " + ";
            desc += yName + "(" + std::to_string(h) + "番)";
            han += h;
        };
        if (declaredRiichi) {
            addYaku("立直", 1);
            if (isIppatsu) addYaku("一发", 1);
        }
        if (menQing && isSelfDraw) addYaku("门前清自摸", 1);
        if (isGangBloom) addYaku("岭上开花", 1);
        if (isTanyao) addYaku("断幺九", 1);
        if (hasDragon) addYaku("役牌三元", 1);
        if (isChiitoi) addYaku("七对子", 2);
        if (isToitoi && !isChiitoi) addYaku("对对胡", 2);
        if (isHalfFlush) addYaku("混一色", menQing ? 3 : 2);
        if (isFlush) addYaku("清一色", menQing ? 6 : 5);
        if (han == 0) addYaku("平和保底", 1);

        int doraCnt = 0;
        for (const auto& t : hand) if (t == doraTile) doraCnt++;
        for (const auto& m : melds) for (const auto& t : m.tiles) if (t == doraTile) doraCnt++;
        if (doraCnt > 0) addYaku("宝牌(" + doraTile.label + ")", doraCnt);

        int totalPay = 1000 * (1 << std::min(han - 1, 4));
        std::string rankName = std::to_string(han) + "番";
        if (han >= 13) { totalPay = 32000; rankName = "累计役满(" + std::to_string(han) + "番)"; }
        else if (han >= 11) { totalPay = 24000; rankName = "三倍满(" + std::to_string(han) + "番)"; }
        else if (han >= 8)  { totalPay = 16000; rankName = "倍满(" + std::to_string(han) + "番)"; }
        else if (han >= 6)  { totalPay = 12000; rankName = "跳满(" + std::to_string(han) + "番)"; }
        else if (han == 5)  { totalPay = 8000;  rankName = "满贯(5番)"; }

        if (isSelfDraw) {
            int eachPay = (totalPay / 3 / 100) * 100;
            res.title = "(日麻) " + winnerName + " 自摸！ " + rankName;
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -eachPay;
            res.scoreDeltas.at(winnerSeat) = eachPay * 3;
        } else {
            res.title = "(日麻) " + winnerName + " 荣和(点炮)！ " + rankName;
            res.scoreDeltas.at(loserSeat) = -totalPay;
            res.scoreDeltas.at(winnerSeat) = totalPay;
        }
        res.details = desc + " ｜ 总计 " + std::to_string(totalPay) + " 点" + (isSelfDraw ? "（三家均摊）" : "（放铳全包）");
    } else if (gameMode == 2 || gameMode == 4) {
        int fan = 0;
        std::string desc = "平胡(1倍)";
        if (isSelfDraw) { fan += 1; desc += " + 自摸(1番)"; }
        if (isGangBloom) { fan += 1; desc += " + 杠上开花(1番)"; }
        if (isChiitoi) { fan += 2; desc += " + 暗七对(2番)"; }
        else if (isToitoi) { fan += 1; desc += " + 对对胡(1番)"; }
        if (isFlush) { fan += 2; desc += " + 清一色(2番)"; }

        std::map<int, int> allCnt;
        for (const auto& t : hand) allCnt[t.suit * 100 + t.val]++;
        for (const auto& m : melds) for (const auto& t : m.tiles) allCnt[t.suit * 100 + t.val]++;
        int roots = 0;
        for (const auto& kv : allCnt) if (kv.second == 4) roots++;
        if (roots > 0) {
            fan += roots;
            desc += " + 带" + std::to_string(roots) + "根(+" + std::to_string(roots) + "番)";
        }

        int mult = 1 << std::min(fan, 5);
        int basePay = 500 * mult;
        std::string scModeTag = (gameMode == 4) ? "(四川血流) " : "(四川血战) ";
        if (isSelfDraw) {
            res.title = scModeTag + winnerName + " 自摸胡牌！共 " + std::to_string(mult) + " 倍";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -basePay;
            res.scoreDeltas.at(winnerSeat) = basePay * 3;
        } else {
            res.title = scModeTag + winnerName + " 点炮胡牌！共 " + std::to_string(mult) + " 倍";
            res.scoreDeltas.at(loserSeat) = -basePay;
            res.scoreDeltas.at(winnerSeat) = basePay;
        }
        res.details = desc + " ｜ 公式：500×" + std::to_string(mult) + "倍=" + std::to_string(basePay) + (isSelfDraw ? "×3家" : "(点炮)");
    } else if (gameMode == 3) {
        int mult = 1;
        std::string desc = "推倒平胡(1倍)";
        if (isSelfDraw) { mult += 1; desc += " + 自摸(+1倍)"; }
        if (isGangBloom) { mult += 2; desc += " + 杠上开花(+2倍)"; }
        if (isChiitoi) { mult += 2; desc += " + 七对子(+2倍)"; }
        if (isFlush) { mult += 3; desc += " + 清一色(+3倍)"; }
        else if (isHalfFlush) { mult += 1; desc += " + 混一色(+1倍)"; }

        for (int k = 0; k < 4 && !wall.empty(); ++k) {
            Tile ht = wall.back();
            wall.pop_back();
            res.horseTiles.push_back(ht);
            bool isHit = (ht.suit < 3 && (ht.val == 1 || ht.val == 5 || ht.val == 9)) || (ht.suit == 3 && ht.val == 1);
            if (isHit) res.hitHorseCount++;
        }
        if (res.hitHorseCount > 0) {
            mult += res.hitHorseCount;
            desc += " + 中" + std::to_string(res.hitHorseCount) + "马(+" + std::to_string(res.hitHorseCount) + "倍)";
        } else {
            desc += " + 买马未中";
        }

        int baseScore = 600 * mult;
        if (isSelfDraw) {
            res.title = "(广东推倒胡) " + winnerName + " 自摸！总计 " + std::to_string(mult) + " 倍";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -baseScore;
            res.scoreDeltas.at(winnerSeat) = baseScore * 3;
        } else {
            int pay = baseScore * 2;
            res.title = "(广东推倒胡) " + winnerName + " 抢胡(点炮)！总计 " + std::to_string(mult) + " 倍";
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：600×" + std::to_string(mult) + "倍=" + std::to_string(baseScore) + (isSelfDraw ? "×3家" : "×2(点炮)");
    } else if (gameMode == 5) {
        int fan = 1;
        std::string desc = "平胡(1番)";
        if (isSelfDraw) { fan += 2; desc += " + 自摸(2番)"; }
        if (isGangBloom) { fan += 4; desc += " + 杠上开花(4番)"; }
        if (menQing) { fan += 2; desc += " + 门前清(2番)"; }
        if (hasDragon) { fan += 2; desc += " + 箭刻(2番)"; }
        if (isChiitoi) { fan += 12; desc += " + 七对子(12番)"; }
        else if (isToitoi) { fan += 6; desc += " + 碰碰胡(6番)"; }
        if (isFlush) { fan += 16; desc += " + 清一色(16番)"; }
        else if (isHalfFlush) { fan += 6; desc += " + 混一色(6番)"; }

        int unit = 300 * fan;
        if (isSelfDraw) {
            res.title = "(大众麻将) " + winnerName + " 自摸！共 " + std::to_string(fan) + " 番";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -unit;
            res.scoreDeltas.at(winnerSeat) = unit * 3;
        } else {
            int pay = unit * 2;
            res.title = "(大众麻将) " + winnerName + " 点炮胡！共 " + std::to_string(fan) + " 番";
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：300×" + std::to_string(fan) + "番=" + std::to_string(unit) + (isSelfDraw ? "×3家" : "×2(点炮)");
        } else if (gameMode == 6) {
        int mult = 2;
        std::string desc = "红中自摸(2倍)";
        int hzCnt = 0;
        for (const auto& t : hand) if (t.suit == 3 && t.val == 5) hzCnt++;
        if (hzCnt == 4) { mult += 6; desc += " + 四红中大喜(+6倍)"; }
        else if (hzCnt == 0) { mult += 2; desc += " + 无红中硬胡(+2倍)"; }
        if (isGangBloom) { mult += 2; desc += " + 杠上开花(+2倍)"; }
        bool isHzSevenPairs = isChiitoi;
        if (!isHzSevenPairs && melds.empty() && hand.size() == 14) {
            std::map<int, int> pCnt;
            int oddC = 0;
            for (const auto& t : hand) if (!(t.suit == 3 && t.val == 5)) pCnt[t.suit * 100 + t.val]++;
            for (const auto& kv : pCnt) if (kv.second % 2 != 0) oddC++;
            if (hzCnt >= oddC) isHzSevenPairs = true;
        }
        if (isHzSevenPairs) { mult += 2; desc += " + 七对子(+2倍)"; }
        if (isFlush) { mult += 3; desc += " + 清一色(+3倍)"; }

        for (int k = 0; k < 4 && !wall.empty(); ++k) {
            Tile ht = wall.back(); wall.pop_back();
            res.horseTiles.push_back(ht);
            bool isHit = (ht.suit < 3 && (ht.val == 1 || ht.val == 5 || ht.val == 9)) || (ht.suit == 3 && ht.val == 5);
            if (isHit) res.hitHorseCount++;
        }
        if (res.hitHorseCount > 0) {
            mult += res.hitHorseCount;
            desc += " + 中" + std::to_string(res.hitHorseCount) + "马(+" + std::to_string(res.hitHorseCount) + "倍)";
        } else {
            desc += " + 买马未中";
        }
        int basePay = 500 * mult;
        res.title = "(红中麻将) " + winnerName + " 自摸！总计 " + std::to_string(mult) + " 倍";
        for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -basePay;
        res.scoreDeltas.at(winnerSeat) = basePay * 3;
        res.details = desc + " ｜ 公式：500×" + std::to_string(mult) + "倍=" + std::to_string(basePay) + "×3家";
    } else if (gameMode == 7) {
        int flowers = 1 + streakCount;
        std::string desc = "底花(1) + 补花(" + std::to_string(streakCount) + ")";
        if (menQing) { flowers += 2; desc += " + 门清(2花)"; }
        if (isSelfDraw) { flowers += 1; desc += " + 自摸(1花)"; }
        if (isGangBloom) { flowers += 2; desc += " + 杠开(2花)"; }
        if (hasDragon) { flowers += 2; desc += " + 箭刻(2花)"; }
        if (isToitoi) { flowers += 4; desc += " + 碰碰胡(4花)"; }
        if (isFlush) { flowers += 8; desc += " + 清一色(8花)"; }
        else if (isHalfFlush) { flowers += 4; desc += " + 混一色(4花)"; }

        bool isLezi = (flowers >= 20);
        int finalFlowers = std::min(20, flowers);
        int unit = 300 * finalFlowers;
        std::string tag = isLezi ? "【勒子封顶 20花】" : ("共 " + std::to_string(finalFlowers) + " 花");
        if (isSelfDraw) {
            res.title = "(上海敲麻) " + winnerName + " 自摸！ " + tag;
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -unit;
            res.scoreDeltas.at(winnerSeat) = unit * 3;
        } else {
            int pay = unit * 2;
            res.title = "(上海敲麻) " + winnerName + " 点炮胡！ " + tag;
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：300×" + std::to_string(finalFlowers) + "花=" + std::to_string(unit) + (isSelfDraw ? "×3家" : "×2(点炮)");
    } else if (gameMode == 8) {
        int mult = 1;
        std::string desc = "天津平胡(1倍)";
        int hunCnt = 0;
        for (const auto& t : hand) if (t == doraTile) hunCnt++;

        // 严谨检测一条龙：必须从立牌 hand 中真实扣除同花色 1~9（缺张可用混儿牌补），且剩余手牌仍能合法胡牌！
        bool hasDragonLine = false;
        int dragonSuit = -1;
        for (int s = 0; s < 3; ++s) {
            std::vector<Tile> rem = hand;
            int needHun = 0;
            for (int v = 1; v <= 9; ++v) {
                bool removed = false;
                for (auto it = rem.begin(); it != rem.end(); ++it) {
                    if (it->suit == s && it->val == v && !(*it == doraTile)) {
                        rem.erase(it);
                        removed = true;
                        break;
                    }
                }
                if (!removed) needHun++;
            }
            if (needHun <= hunCnt) {
                for (int k = 0; k < needHun; ++k) {
                    for (auto it = rem.begin(); it != rem.end(); ++it) {
                        if (*it == doraTile) { rem.erase(it); break; }
                    }
                }
                if (canWinWithLaizi(rem, doraTile.suit, doraTile.val)) {
                    hasDragonLine = true;
                    dragonSuit = s;
                    break;
                }
            }
        }

        // 严谨检测捉五魁：胡牌张为五万，且从立牌中剥离 4万+5万+6万 顺子后剩余手牌依然能合法胡牌
        Tile lastT = hand.empty() ? Tile{-1, -1, ""} : hand.back();
        bool isZhuoWuKui = false;
        if (lastT.suit == 0 && lastT.val == 5 && !(doraTile.suit == 0 && doraTile.val == 5) &&
            hasTileVal(hand, 0, 4) && hasTileVal(hand, 0, 6)) {
            std::vector<Tile> remZ = hand;
            for (int vTarget : {4, 5, 6}) {
                for (auto it = remZ.begin(); it != remZ.end(); ++it) {
                    if (it->suit == 0 && it->val == vTarget) { remZ.erase(it); break; }
                }
            }
            if (canWinWithLaizi(remZ, doraTile.suit, doraTile.val)) isZhuoWuKui = true;
        }
        // 检测混儿吊 (最后一张胡牌本身就是混儿牌)
        bool isHunDiao = (!hand.empty() && lastT == doraTile);

        if (hunCnt == 4) { mult *= 8; desc += " + 四混儿天胡(×8)"; }
        else if (hunCnt == 0) { mult *= 2; desc += " + 没混儿硬胡(×2)"; }
        if (isSelfDraw) { mult *= 2; desc += " + 自摸(×2)"; }
        if (isGangBloom) { mult *= 2; desc += " + 杠上开花(×2)"; }
        if (isZhuoWuKui) { mult *= 4; desc += " + 捉五魁(×4)"; }
        if (isHunDiao) { mult *= 2; desc += " + 混儿吊(×2)"; }
        if (hasDragonLine) {
            if (dragonSuit == doraTile.suit) { mult *= 8; desc += " + 本混儿龙(×8)"; }
            else { mult *= 4; desc += " + 一条龙(×4)"; }
        }
        if (isToitoi) { mult *= 2; desc += " + 碰碰胡(×2)"; }
        if (isFlush) { mult *= 4; desc += " + 清一色(×4)"; }
        else if (isHalfFlush) { mult *= 2; desc += " + 混一色(×2)"; }

        int unit = 400 * mult;
        if (isSelfDraw) {
            res.title = "(天津麻将) " + winnerName + " 自摸！总计 " + std::to_string(mult) + " 倍";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -unit;
            res.scoreDeltas.at(winnerSeat) = unit * 3;
        } else {
            int pay = unit * 2;
            res.title = "(天津麻将) " + winnerName + " 点炮胡！总计 " + std::to_string(mult) + " 倍";
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：400×" + std::to_string(mult) + "倍=" + std::to_string(unit) + (isSelfDraw ? "×3家" : "×2(点炮)");
    } else if (gameMode == 9) {
        Tile upJing = doraTile;
        Tile dnJing = getNextDoraTile(upJing);
        int upCnt = 0, dnCnt = 0;
        for (const auto& t : hand) {
            if (t == upJing) upCnt++;
            else if (t == dnJing) dnCnt++;
        }
        int jingTotal = upCnt + dnCnt;
        int mult = 1;
        std::string desc = "南昌平胡(1倍)";
        Tile lastT = hand.empty() ? Tile{-1, -1, ""} : hand.back();
        bool isJingDiao = (!hand.empty() && (lastT == upJing || lastT == dnJing));

        if (jingTotal == 0) { mult *= 2; desc += " + 德国无精硬胡(×2)"; }
        if (isJingDiao) { mult *= 2; desc += " + 精吊单吊(×2)"; }
        if (isSelfDraw) { mult *= 2; desc += " + 自摸(×2)"; }
        if (isGangBloom) { mult *= 2; desc += " + 杠上开花(×2)"; }
        if (isChiitoi) { mult *= 2; desc += " + 七对子(×2)"; }
        else if (isToitoi) { mult *= 2; desc += " + 碰碰胡(×2)"; }
        if (isFlush) { mult *= 4; desc += " + 清一色(×4)"; }
        else if (isHalfFlush) { mult *= 2; desc += " + 混一色(×2)"; }

        int jingBonus = (upCnt * 2 + dnCnt * 1) * 300;
        if (jingTotal >= 5) {
            jingBonus *= 2;
            desc += " + 冲关精分翻倍";
        }
        if (jingTotal > 0) {
            desc += " + 上下精(" + std::to_string(upCnt) + "正" + std::to_string(dnCnt) + "副=+" + std::to_string(jingBonus) + ")";
        }

        int unit = 400 * mult + jingBonus;
        if (isSelfDraw) {
            res.title = "(南昌麻将) " + winnerName + " 自摸！总计 " + std::to_string(mult) + " 倍";
            for (int i = 0; i < 4; ++i) if (i != winnerSeat) res.scoreDeltas.at(i) = -unit;
            res.scoreDeltas.at(winnerSeat) = unit * 3;
        } else {
            int pay = unit * 2;
            res.title = "(南昌麻将) " + winnerName + " 点炮胡！总计 " + std::to_string(mult) + " 倍";
            res.scoreDeltas.at(loserSeat) = -pay;
            res.scoreDeltas.at(winnerSeat) = pay;
        }
        res.details = desc + " ｜ 公式：(400×" + std::to_string(mult) + "倍+" + std::to_string(jingBonus) + "精)=" + std::to_string(unit) + (isSelfDraw ? "×3家" : "×2(点炮)");
    }
    return res;
}
bool checkHasValidRiichiYaku(
const std::vector<Tile>& hand, const std::vector<Meld>& melds, bool isSelfDraw, bool declaredRiichi) {
    if (declaredRiichi || isSelfDraw) return true;
    bool menQing = true, hasChow = false;
    for (const auto& m : melds) {
        if (m.type != 3) menQing = false;
        if (m.type == 0) hasChow = true;
    }
    if (menQing && isSevenPairs(hand)) return true;
    bool hasDragon = false, isTanyao = false, isFlush = false, isHalfFlush = false;
    analyzeTraits(hand, melds, hasDragon, isTanyao, isFlush, isHalfFlush);
    if (hasDragon || isTanyao || isFlush || isHalfFlush) return true;
    if (!hasChow && canWinShape(hand, false, false)) return true;
    return false;
}

std::vector<Tile> getTenpaiTiles(const std::vector<Tile>& hand, bool isRiichiMode, int laiziSuit = -1, int laiziVal = -1) {
    std::vector<Tile> waits;
    if (hand.size() % 3 != 1) return waits;
    for (int s = 0; s < 4; ++s) {
        int maxV = (s < 3) ? 9 : 7;
        for (int v = 1; v <= maxV; ++v) {
            Tile cand{s, v, makeTileLabel(s, v)};
            auto testHand = hand;
            testHand.push_back(cand);
            bool ok = (laiziSuit >= 0) ? canWinWithLaizi(testHand, laiziSuit, laiziVal) : canWinShape(testHand, isRiichiMode, true);
            if (ok) waits.push_back(cand);
        }
    }
    return waits;
}

int countTile(const std::vector<Tile>& hand, const Tile& t) {
    int c = 0;
    for (const auto& x : hand) if (x == t) c++;
    return c;
}

int pickAIDiscard(const std::vector<Tile>& hand, int voidSuit = -1, int laiziSuit = -1, int laiziVal = -1) {
    if (voidSuit >= 0) {
        for (int i = 0; i < (int)hand.size(); ++i) {
            if (hand.at(i).suit == voidSuit) return i;
        }
    }
    int bestIdx = 0, lowestScore = 99999;
    for (int i = 0; i < (int)hand.size(); ++i) {
        int score = 0;
        const Tile& t = hand.at(i);
        if (laiziSuit >= 0 && t.suit == laiziSuit && t.val == laiziVal) { score += 30000; }
        for (int j = 0; j < (int)hand.size(); ++j) {
            if (i == j) continue;
            if (hand.at(j) == t) score += 10;
            else if (t.suit < 3 && hand.at(j).suit == t.suit && std::abs(hand.at(j).val - t.val) == 1) score += 6;
            else if (t.suit < 3 && hand.at(j).suit == t.suit && std::abs(hand.at(j).val - t.val) == 2) score += 3;
        }
        if (t.suit == 3) score -= 2;
        if (score < lowestScore) { lowestScore = score; bestIdx = i; }
    }
    return bestIdx;
}

struct CachedText {
    SDL_Texture* tex;
    int w;
    int h;
};
std::map<std::string, CachedText> gTextCache;

void drawTextImpl(SDL_Renderer* ren, TTF_Font* font, const std::string& text, int x, int y, int maxW, SDL_Color color) {
    if (!ren || !font || text.empty()) return;
    if (maxW > 0) {
        static std::map<std::string, std::vector<std::string>> sWrapCache;
        std::string wKey = std::to_string((uintptr_t)font) + "|" + std::to_string(maxW) + "|" + text;
        auto wit = sWrapCache.find(wKey);
        if (wit == sWrapCache.end()) {
            std::vector<std::string> lines;
            std::string curLine;
            size_t i = 0;
            while (i < text.size()) {
                unsigned char c = (unsigned char)text[i];
                if (c == '\n') {
                    lines.push_back(curLine);
                    curLine.clear();
                    i++;
                    continue;
                }
                size_t charLen = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));
                if (charLen == 0) charLen = 1;
                if (i + charLen > text.size()) charLen = text.size() - i;
                std::string ch = text.substr(i, charLen);
                std::string testLine = curLine + ch;
                int w = 0, h = 0;
                if (TTF_SizeUTF8(font, testLine.c_str(), &w, &h) != 0) w = (int)testLine.size() * 20; w /= 2;
                if (!curLine.empty() && w > maxW) {
                    lines.push_back(curLine);
                    curLine = ch;
                } else {
                    curLine = testLine;
                }
                i += charLen;
            }
            if (!curLine.empty()) lines.push_back(curLine);
            if (sWrapCache.size() > 1000) sWrapCache.clear();
            wit = sWrapCache.emplace(wKey, std::move(lines)).first;
        }
        int lineH = std::max(16, TTF_FontLineSkip(font) / 2);
        for (size_t idx = 0; idx < wit->second.size(); ++idx) {
            if (!wit->second[idx].empty()) {
                drawTextImpl(ren, font, wit->second[idx], x, y + (int)idx * lineH, 0, color);
            }
        }
        return;
    }

    auto renderSeg = [&](TTF_Font* fUse, const std::string& seg, int sx, int sy) {
        if (!fUse || seg.empty()) return 0;
        std::string key = std::to_string((uintptr_t)fUse) + "|0|" + std::to_string(color.r) + "_" + std::to_string(color.g) + "_" + std::to_string(color.b) + "|" + seg;
        auto it = gTextCache.find(key);
        if (it == gTextCache.end()) {
            if (gTextCache.size() > 8000) return 0;
            SDL_Surface* surf = TTF_RenderUTF8_Blended(fUse, seg.c_str(), color);
            if (!surf) return 0;
            SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
            SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
            CachedText ct{tex, surf->w / 2, surf->h / 2};
            SDL_FreeSurface(surf);
            if (!tex) return 0;
            it = gTextCache.emplace(key, ct).first;
        }
        if (it->second.tex) { SDL_Rect dst = {sx, sy, it->second.w, it->second.h}; SDL_RenderCopy(ren, it->second.tex, nullptr, &dst); return it->second.w; }
        return 0;
    };
    int fh = TTF_FontHeight(font);
    TTF_Font* fbFont = (fh >= 56) ? gFallbackBig : ((fh >= 34) ? gFallbackSmall : gFallbackTag);
    if (!fbFont || fbFont == font) { renderSeg(font, text, x, y); return; }
    int curX = x; std::string runStr; bool runUsePrimary = true; size_t idx = 0;
    while (idx < text.size()) {
        unsigned char c0 = (unsigned char)text[idx];
        size_t clen = (c0 < 0x80) ? 1 : ((c0 & 0xE0) == 0xC0 ? 2 : ((c0 & 0xF0) == 0xE0 ? 3 : 4));
        if (clen == 0 || idx + clen > text.size()) clen = 1;
        uint32_t cp = (clen == 1) ? c0 : ((clen == 2) ? (((c0 & 0x1F) << 6) | (text[idx+1] & 0x3F)) : ((clen == 3) ? (((c0 & 0x0F) << 12) | ((text[idx+1] & 0x3F) << 6) | (text[idx+2] & 0x3F)) : 0x1F000));
        int gAdv = 0;
        bool hasGlyph = (cp >= 0x4E00 && cp <= 0x9FFF && TTF_GlyphIsProvided32(font, cp) && TTF_GlyphMetrics32(font, cp, nullptr, nullptr, nullptr, nullptr, &gAdv) == 0 && gAdv > 4);
        if (runStr.empty()) { runUsePrimary = hasGlyph; runStr = text.substr(idx, clen); }
        else if (hasGlyph == runUsePrimary) { runStr += text.substr(idx, clen); }
        else {
            TTF_Font* fActive = runUsePrimary ? font : fbFont;
            int dy = runUsePrimary ? 0 : std::max(0, (TTF_FontAscent(font) - TTF_FontAscent(fbFont)) / 2 - 1);
            curX += renderSeg(fActive, runStr, curX, y + dy);
            runUsePrimary = hasGlyph; runStr = text.substr(idx, clen);
        }
        idx += clen;
    }
    if (!runStr.empty()) {
        TTF_Font* fActive = runUsePrimary ? font : fbFont;
        int dy = runUsePrimary ? 0 : std::max(0, (TTF_FontAscent(font) - TTF_FontAscent(fbFont)) / 2 - 1);
        renderSeg(fActive, runStr, curX, y + dy);
    }
}

void drawText(SDL_Renderer* ren, TTF_Font* font, const std::string& text, int x, int y, SDL_Color color) {
    drawTextImpl(ren, font, text, x, y, 0, color);
}

void drawTextWrapped(SDL_Renderer* ren, TTF_Font* font, const std::string& text, int x, int y, int maxW, SDL_Color color) {
    drawTextImpl(ren, font, text, x, y, maxW, color);
}

void drawCircle(SDL_Renderer* ren, int cx, int cy, int r, SDL_Color col) {
    SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r * r) SDL_RenderDrawPoint(ren, cx + dx, cy + dy);
        }
    }
}

void drawPip(SDL_Renderer* ren, int cx, int cy, int r, SDL_Color outerCol) {
    drawCircle(ren, cx, cy, r, outerCol);
    if (r >= 4) {
        drawCircle(ren, cx, cy, std::max(2, r - 2), {252, 251, 247, 255});
        drawCircle(ren, cx, cy, std::max(1, r - 4), outerCol);
        if (r >= 6) drawCircle(ren, cx, cy, std::max(1, r / 4), {252, 251, 247, 255});
    } else {
        drawCircle(ren, cx, cy, std::max(1, r / 2), {252, 251, 247, 255});
    }
}

void drawBamboo(SDL_Renderer* ren, int x, int y, int w, int h, SDL_Color col) {
    int rad = std::max(2, w / 2);
    int cx = x + w / 2;
    auto drawSeg = [&](int yTop, int segH) {
        if (segH <= 2) return;
        int cy1 = yTop + rad;
        int cy2 = std::max(cy1, yTop + segH - rad);
        drawCircle(ren, cx, cy1, rad, col);
        drawCircle(ren, cx, cy2, rad, col);
        SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
        SDL_Rect body = {cx - rad, cy1, rad * 2 + 1, cy2 - cy1};
        SDL_RenderFillRect(ren, &body);
        SDL_Rect knot1 = {cx - rad - 1, cy1, rad * 2 + 3, 2};
        SDL_Rect knot2 = {cx - rad - 1, std::max(cy1, cy2 - 1), rad * 2 + 3, 2};
        SDL_RenderFillRect(ren, &knot1);
        SDL_RenderFillRect(ren, &knot2);

    };
    int halfH = h / 2 - 1;
    drawSeg(y, halfH);
    drawSeg(y + h / 2 + 1, halfH);
}
void drawMahjongTile(SDL_Renderer* ren, TTF_Font* fontBig, TTF_Font* fontSmall, const Tile& t, SDL_Rect rect, bool selected, int perspSide = 0) {
    auto fillTrap = [&](float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, SDL_Color col) {
        SDL_Vertex v[4] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}, {{x4, y4}, col, {0, 0}}};
        int ix[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(ren, nullptr, v, 4, ix, 6);
    };

    int sideOff = (perspSide < 0) ? 4 : ((perspSide > 0) ? -4 : 0);
    // 1. 桌面柔和投影
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_Rect dropSh = {rect.x + sideOff + 2, rect.y + (selected ? 10 : 6), rect.w, rect.h};
    SDL_SetRenderDrawColor(ren, 8, 16, 12, selected ? 150 : 115);
    SDL_RenderFillRect(ren, &dropSh);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

    // 2. 真实中心灭点透视 + 前白后绿双拼立体平行四边形侧面
    float topH = (rect.h >= 85) ? 12.0f : 6.0f;
    float jadeTopH = (rect.h >= 85) ? 5.5f : 2.8f;
    float whiteTopH = topH - jadeTopH;
    float distFromCenter = (640.0f - (rect.x + rect.w * 0.5f)) / 520.0f;
    float sideW = (perspSide != 0) ? std::max(-9.0f, std::min(9.0f, distFromCenter * 9.0f)) : 0.0f;
    if (std::abs(sideW) < 1.2f) sideW = 0.0f;
    float xL = (float)rect.x, xR = (float)(rect.x + rect.w);
    float yTopFace = (float)rect.y, yBotFace = (float)(rect.y + rect.h);

    if (rect.h >= 50) {
        float ratioW = whiteTopH / topH; // 前白占比
        float yMid = yTopFace - whiteTopH;
        float yBack = yTopFace - topH;

        // 牌顶：后半翠绿牌背 + 前半象牙白牌顶
        fillTrap(xL + sideW, yBack, xR + sideW, yBack,
                 xR + sideW * ratioW, yMid, xL + sideW * ratioW, yMid, {18, 136, 72, 255});
        SDL_Color topBoneCol = selected ? SDL_Color{255, 246, 175, 255} : SDL_Color{242, 244, 247, 255};
        fillTrap(xL + sideW * ratioW, yMid, xR + sideW * ratioW, yMid,
                 xR, yTopFace, xL, yTopFace, topBoneCol);

        // 侧壁：同步前白(xEdge -> xMid) + 后绿(xMid -> xEdge+sideW)，白绿分界线完美连通！
        if (sideW > 0) {
            float xMidTop = xR + sideW * ratioW;
            // 前半象牙白侧壁
            fillTrap(xR, yTopFace, xMidTop, yMid,
                     xMidTop, yBotFace - whiteTopH, xR, yBotFace, selected ? SDL_Color{245, 232, 150, 255} : SDL_Color{226, 229, 234, 255});
            // 后半翠绿牌背侧壁
            fillTrap(xMidTop, yMid, xR + sideW, yBack,
                     xR + sideW, yBotFace - topH, xMidTop, yBotFace - whiteTopH, {15, 118, 62, 255});
            // 轮廓与白绿中缝线
            SDL_SetRenderDrawColor(ren, 12, 78, 42, 255);
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)yMid, (int)(xR + sideW), (int)yBack);
            SDL_RenderDrawLine(ren, (int)(xR + sideW), (int)yBack, (int)(xR + sideW), (int)(yBotFace - topH));
            SDL_RenderDrawLine(ren, (int)(xR + sideW), (int)(yBotFace - topH), (int)xMidTop, (int)(yBotFace - whiteTopH));
            SDL_SetRenderDrawColor(ren, 140, 145, 152, 255);
            SDL_RenderDrawLine(ren, (int)xR, (int)yTopFace, (int)xMidTop, (int)yMid);
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)yMid, (int)xMidTop, (int)(yBotFace - whiteTopH));
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)(yBotFace - whiteTopH), (int)xR, (int)yBotFace);
        } else if (sideW < 0) {
            float xMidTop = xL + sideW * ratioW;
            // 前半象牙白侧壁
            fillTrap(xMidTop, yMid, xL, yTopFace,
                     xL, yBotFace, xMidTop, yBotFace - whiteTopH, selected ? SDL_Color{245, 232, 150, 255} : SDL_Color{226, 229, 234, 255});
            // 后半翠绿牌背侧壁
            fillTrap(xL + sideW, yBack, xMidTop, yMid,
                     xMidTop, yBotFace - whiteTopH, xL + sideW, yBotFace - topH, {15, 118, 62, 255});
            // 轮廓与白绿中缝线
            SDL_SetRenderDrawColor(ren, 12, 78, 42, 255);
            SDL_RenderDrawLine(ren, (int)(xL + sideW), (int)yBack, (int)xMidTop, (int)yMid);
            SDL_RenderDrawLine(ren, (int)(xL + sideW), (int)yBack, (int)(xL + sideW), (int)(yBotFace - topH));
            SDL_RenderDrawLine(ren, (int)(xL + sideW), (int)(yBotFace - topH), (int)xMidTop, (int)(yBotFace - whiteTopH));
            SDL_SetRenderDrawColor(ren, 140, 145, 152, 255);
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)yMid, (int)xL, (int)yTopFace);
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)yMid, (int)xMidTop, (int)(yBotFace - whiteTopH));
            SDL_RenderDrawLine(ren, (int)xMidTop, (int)(yBotFace - whiteTopH), (int)xL, (int)yBotFace);
        }

        // 牌顶外框与白绿分界线
        SDL_SetRenderDrawColor(ren, 12, 78, 42, 255);
        SDL_RenderDrawLine(ren, (int)(xL + sideW), (int)yBack, (int)(xR + sideW), (int)yBack);
        SDL_SetRenderDrawColor(ren, 140, 145, 152, 255);
        SDL_RenderDrawLine(ren, (int)(xL + sideW * ratioW), (int)yMid, (int)(xR + sideW * ratioW), (int)yMid);
    }

    // 3. 纯净亮白牌面主体（仅选中牌高亮柔和黄色）
    SDL_SetRenderDrawColor(ren, selected ? 255 : 255, selected ? 248 : 255, selected ? 185 : 255, 255);
    SDL_RenderFillRect(ren, &rect);

    // 4. 《雀魂》式顶部镜面高光带（仅未选中牌显示，选中牌 100% 高亮黄色填满）
    if (rect.h >= 36 && !selected) {
        SDL_Rect topGloss = {rect.x + 2, rect.y + 2, rect.w - 4, std::max(4, rect.h * 16 / 100)};
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderFillRect(ren, &topGloss);
    }

    // 5. 立体倒角高光框（左/上亮白高光，右/下暖灰暗边，选中金色流光）
    SDL_SetRenderDrawColor(ren, selected ? 234 : 158, selected ? 179 : 150, selected ? 8 : 132, 255);
    SDL_RenderDrawRect(ren, &rect);
    if (rect.w >= 30 && rect.h >= 36) {
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderDrawLine(ren, rect.x + 1, rect.y + 1, rect.x + rect.w - 2, rect.y + 1);
        SDL_RenderDrawLine(ren, rect.x + 1, rect.y + 1, rect.x + 1, rect.y + rect.h - 2);
        SDL_SetRenderDrawColor(ren, selected ? 245 : 228, selected ? 185 : 222, selected ? 24 : 206, 255);
        SDL_RenderDrawLine(ren, rect.x + 1, rect.y + rect.h - 2, rect.x + rect.w - 2, rect.y + rect.h - 2);
        SDL_RenderDrawLine(ren, rect.x + rect.w - 2, rect.y + 1, rect.x + rect.w - 2, rect.y + rect.h - 2);
    }

    if (gGlTileFontHand && !(t.suit == 3 && t.val == 7)) {
        static std::map<int, SDL_Texture*> sGlColorCache;
        int key = (rect.w < 46 ? 10000 : 0) + t.suit * 100 + t.val;
        SDL_Texture* cachedTx = nullptr;
        auto it = sGlColorCache.find(key);
        if (it != sGlColorCache.end()) {
            cachedTx = it->second;
        } else {
            uint32_t cp = 0;
            if (t.suit == 0 && t.val >= 1 && t.val <= 9) cp = 0x1F007 + (t.val - 1);
            else if (t.suit == 2 && t.val >= 1 && t.val <= 9) cp = 0x1F010 + (t.val - 1);
            else if (t.suit == 1 && t.val >= 1 && t.val <= 9) cp = 0x1F019 + (t.val - 1);
            else if (t.suit == 3 && t.val >= 1 && t.val <= 7) cp = 0x1F000 + (t.val - 1);
            else if (t.suit == 4 && t.val >= 1 && t.val <= 8) {
                uint32_t fCps[8] = {0x1F026, 0x1F027, 0x1F028, 0x1F029, 0x1F022, 0x1F023, 0x1F025, 0x1F024};
                cp = fCps[t.val - 1];
            }
            if (cp != 0) {
                char u8[5] = {0};
                u8[0] = (char)(0xF0 | ((cp >> 18) & 0x07));
                u8[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
                u8[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
                u8[3] = (char)(0x80 | (cp & 0x3F));
                SDL_Surface* rawSf = TTF_RenderUTF8_Blended(gGlTileFontHand, u8, {255, 255, 255, 255});
                if (rawSf) {
                    SDL_Surface* sf = SDL_ConvertSurfaceFormat(rawSf, SDL_PIXELFORMAT_RGBA32, 0);
                    SDL_FreeSurface(rawSf);
                    if (sf) {
                        // 裁掉字体自带外框线（约12%边缘），让雕刻主图案饱满放大且消除重框
                        int cropX = sf->w * 7 / 100;
                        int cropY = sf->h * 7 / 100;
                        int cw = std::max(1, sf->w - cropX * 2);
                        int ch = std::max(1, sf->h - cropY * 2);
                        SDL_Surface* sub = SDL_CreateRGBSurfaceWithFormat(0, cw, ch, 32, SDL_PIXELFORMAT_RGBA32);
                        SDL_Rect sRect = {cropX, cropY, cw, ch};
                        SDL_BlitSurface(sf, &sRect, sub, nullptr);
                        SDL_FreeSurface(sf);

                        // 逐像素精准传统国风红/蓝/绿三色套印
                        Uint32* px = (Uint32*)sub->pixels;
                        SDL_Color cB = {16, 48, 142, 255};  // 经典宝蓝
                        SDL_Color cR = {198, 22, 26, 255};  // 经典朱红
                        SDL_Color cG = {14, 118, 52, 255};  // 经典翠绿
                        for (int y = 0; y < ch; ++y) {
                            float ry = (float)y / (float)ch;
                            for (int x = 0; x < cw; ++x) {
                                float rx = (float)x / (float)cw;
                                Uint32 p = px[y * cw + x];
                                Uint8 r0, g0, b0, a0;
                                SDL_GetRGBA(p, sub->format, &r0, &g0, &b0, &a0);
                                if (a0 == 0) continue;
                                SDL_Color col = cB;
                                if (rx < 0.062f || rx > 0.938f || ry < 0.055f || ry > 0.942f) {
                                    col = {168, 162, 152, 255}; // 完整四边石刻内框统一雅致浅灰褐
                                } else
                                if (t.suit == 0) {
                                    // 万字：上半数字宝蓝，下半「萬」字朱红
                                    col = (ry < 0.445f) ? cB : cR;
                                } else if (t.suit == 1) {
                                    // 筒子经典套色
                                    if (t.val == 1) {
                                        float dx = rx - 0.5f, dy = ry - 0.5f, dist = std::sqrt(dx*dx + dy*dy);
                                        col = (dist < 0.17f) ? cR : ((dist < 0.30f) ? cG : cB);
                                    } else if (t.val == 2 || t.val == 4) col = (ry < 0.5f) ? cB : cG;
                                    else if (t.val == 3 || t.val == 5) col = (ry < 0.36f) ? cB : ((ry < 0.64f) ? cR : cG);
                                    else if (t.val == 6) col = (ry < 0.44f) ? cG : cR;
                                    else if (t.val == 7) col = (ry < 0.405f + rx * 0.125f) ? cG : cR;
                                    else if (t.val == 8) col = cB;
                                    else if (t.val == 9) col = (ry < 0.35f) ? cB : ((ry < 0.66f) ? cR : cG);
                                } else if (t.suit == 2) {
                                    // 条子经典套色
                                    if (t.val == 1) col = (ry < 0.33f) ? cR : ((ry < 0.68f) ? cG : cB);
                                    else if (t.val == 2 || t.val == 3 || t.val == 4) col = (ry < 0.5f) ? cB : cG;
                                    else if (t.val == 5) col = (rx > 0.38f && rx < 0.62f && ry > 0.28f && ry < 0.72f) ? cR : cG;
                                    else if (t.val == 7) col = (ry < 0.375f) ? cR : cG;
                                    else if (t.val == 9) col = (rx < 0.36f) ? cB : ((rx < 0.64f) ? cR : cG);
                                    else col = cG;
                                } else if (t.suit == 3) {
                                    if (t.val == 5) col = cR;       // 红中
                                    else if (t.val == 6) col = cG;  // 绿发
                                    else col = cB;                  // 蓝风/白板
                                } else if (t.suit == 4) {
                                    col = (t.val <= 4) ? cR : cG;   // 春夏秋冬红 / 梅兰竹菊绿
                                }
                                px[y * cw + x] = SDL_MapRGBA(sub->format, col.r, col.g, col.b, a0);
                            }
                        }
                        // 对小牌尺寸(rect.w < 46)做 4x4 区域平均抗锯齿降采样，彻底消除斜切缩小跳像素发糊！
                        if (rect.w < 46) {
                            int tw = 48, th = 64;
                            SDL_Surface* sm = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_RGBA32);
                            Uint32* spx = (Uint32*)sub->pixels;
                            Uint32* dpx = (Uint32*)sm->pixels;
                            for (int dy = 0; dy < th; ++dy) {
                                int y0 = dy * ch / th, y1 = std::max(y0 + 1, (dy + 1) * ch / th);
                                for (int dx = 0; dx < tw; ++dx) {
                                    int x0 = dx * cw / tw, x1 = std::max(x0 + 1, (dx + 1) * cw / tw);
                                    int sr = 0, sg = 0, sb = 0, sa = 0, cnt = 0;
                                    for (int sy = y0; sy < y1; ++sy) {
                                        for (int sx = x0; sx < x1; ++sx) {
                                            Uint8 r1, g1, b1, a1;
                                            SDL_GetRGBA(spx[sy * cw + sx], sub->format, &r1, &g1, &b1, &a1);
                                            if (a1 > 0) { sr += r1; sg += g1; sb += b1; }
                                            sa += a1; cnt++;
                                        }
                                    }
                                    if (sa > 0 && cnt > 0) {
                                        // 轻微增强小尺寸下墨迹对比度，让八筒、九条、万字笔锋如刀刻般锐利
                                        Uint8 boostA = (Uint8)std::min(255, (sa / cnt) * 135 / 100);
                                        dpx[dy * tw + dx] = SDL_MapRGBA(sm->format, sr / std::max(1, cnt), sg / std::max(1, cnt), sb / std::max(1, cnt), boostA);
                                    } else {
                                        dpx[dy * tw + dx] = 0;
                                    }
                                }
                            }
                            cachedTx = SDL_CreateTextureFromSurface(ren, sm);
                            SDL_FreeSurface(sm);
                        } else {
                            cachedTx = SDL_CreateTextureFromSurface(ren, sub);
                        }
                        if (cachedTx) {
                            SDL_SetTextureBlendMode(cachedTx, SDL_BLENDMODE_BLEND);
                            SDL_SetTextureScaleMode(cachedTx, SDL_ScaleModeLinear);
                        }
                        SDL_FreeSurface(sub);
                    }
                }
            }
            sGlColorCache[key] = cachedTx;
        }
        if (cachedTx) {
            SDL_Rect dst = {rect.x + 3, rect.y + 3, rect.w - 6, rect.h - 6};
            SDL_RenderCopy(ren, cachedTx, nullptr, &dst);
            return;
        }
    }

    SDL_Color cRed = {205, 30, 30, 255};
    SDL_Color cBlue = {18, 48, 138, 255};
    SDL_Color cGreen = {18, 128, 48, 255};
    SDL_Color cBlack = {18, 48, 138, 255};

    int cx = rect.x + rect.w / 2;
    int cy = rect.y + rect.h / 2;
    bool isHandLarge = (rect.h >= 85 && rect.w >= 46);

    auto drawCenteredText = [&](TTF_Font* f, const std::string& txt, int yPos, SDL_Color col) {
        int tw = 0, th = 0;
        if (TTF_SizeUTF8(f, txt.c_str(), &tw, &th) != 0) { tw = 20; th = 20; }
        int tx = cx - tw / 2;
        if (rect.h >= 60) {
            drawText(ren, f, txt, tx + 1, yPos + 1, {255, 255, 255, 255}); // 凹槽右下反光边
            drawText(ren, f, txt, tx - 1, yPos - 1, {175, 165, 145, 255}); // 凹槽左上暗影
            drawText(ren, f, txt, tx + 1, yPos, col);                      // 笔锋加粗
        }
        drawText(ren, f, txt, tx, yPos, col);
    };

    if (t.suit == 0) {
        std::vector<std::string> nums = {"一", "二", "三", "四", "五", "六", "七", "八", "九"};
        if (isHandLarge) {
            drawCenteredText(fontSmall, nums.at(t.val - 1), rect.y + 8, cBlue);
            drawCenteredText(fontBig, "萬", rect.y + 49, cRed);
        } else if (rect.w >= 120) {
            drawCenteredText(fontSmall, nums.at(t.val - 1), rect.y + 14, cBlue);
            drawCenteredText(fontBig, "萬", rect.y + 96, cRed);
        } else if (rect.w < 38) {
            drawCenteredText(fontSmall, nums.at(t.val - 1), rect.y + 1, cBlue);
            drawCenteredText(fontSmall, "萬", rect.y + rect.h - 21, cRed);
        } else {
            drawCenteredText(fontSmall, nums.at(t.val - 1), rect.y + rect.h * 8 / 100, cBlue);
            drawCenteredText(fontBig, "萬", rect.y + rect.h * 48 / 100, cRed);
        }
    } else if (t.suit == 1) {
        int r = std::max(4, rect.w / 7);
        int xL = rect.x + rect.w * 3 / 10, xR = rect.x + rect.w * 7 / 10;
        int yT = rect.y + rect.h * 22 / 100, yM = cy, yB = rect.y + rect.h * 78 / 100;

        if (t.val == 1) {
            int bigR = std::min(rect.w, rect.h) * 38 / 100;
            drawCircle(ren, cx, cy, bigR, cBlue);
            drawCircle(ren, cx, cy, std::max(3, bigR - 2), {252, 251, 247, 255});
            drawCircle(ren, cx, cy, std::max(3, bigR * 76 / 100), cGreen);
            drawCircle(ren, cx, cy, std::max(2, bigR * 64 / 100), {252, 251, 247, 255});
            drawPip(ren, cx, cy, std::max(4, bigR * 48 / 100), cRed);
        } else if (t.val == 2) {
            drawPip(ren, cx, rect.y + rect.h * 3 / 10, r + 2, cBlue);
            drawPip(ren, cx, rect.y + rect.h * 7 / 10, r + 2, cGreen);
        } else if (t.val == 3) {
            drawPip(ren, xL - 2, yT, r, cBlue);
            drawPip(ren, cx, cy, r, cRed);
            drawPip(ren, xR + 2, yB, r, cGreen);
        } else if (t.val == 4) {
            drawPip(ren, xL, yT + 4, r + 1, cBlue); drawPip(ren, xR, yT + 4, r + 1, cGreen);
            drawPip(ren, xL, yB - 4, r + 1, cGreen); drawPip(ren, xR, yB - 4, r + 1, cBlue);
        } else if (t.val == 5) {
            drawPip(ren, xL, yT + 2, r, cBlue); drawPip(ren, xR, yT + 2, r, cGreen);
            drawPip(ren, cx, cy, r, cRed);
            drawPip(ren, xL, yB - 2, r, cGreen); drawPip(ren, xR, yB - 2, r, cBlue);
        } else if (t.val == 6) {
            drawPip(ren, xL, yT, r, cGreen); drawPip(ren, xR, yT, r, cGreen);
            drawPip(ren, xL, yM + 6, r, cRed); drawPip(ren, xR, yM + 6, r, cRed);
            drawPip(ren, xL, yB + 2, r, cRed); drawPip(ren, xR, yB + 2, r, cRed);
        } else if (t.val == 7) {
            drawPip(ren, xL - 3, yT - 4, r - 1, cGreen);
            drawPip(ren, cx, yT + 5, r - 1, cGreen);
            drawPip(ren, xR + 3, yT + 14, r - 1, cGreen);
            drawPip(ren, xL, yM + 10, r - 1, cRed); drawPip(ren, xR, yM + 10, r - 1, cRed);
            drawPip(ren, xL, yB + 3, r - 1, cRed); drawPip(ren, xR, yB + 3, r - 1, cRed);
        } else if (t.val == 8) {
            for (int row = 0; row < 4; ++row) {
                int py = rect.y + rect.h * (row + 1) / 5;
                drawPip(ren, xL, py, r - 1, cBlue);
                drawPip(ren, xR, py, r - 1, cBlue);
            }
        } else if (t.val == 9) {
            for (int col = 0; col < 3; ++col) {
                int px = rect.x + rect.w * (col + 1) / 4;
                drawPip(ren, px, yT, r - 1, cBlue);
                drawPip(ren, px, yM, r - 1, cRed);
                drawPip(ren, px, yB, r - 1, cGreen);
            }
        }
    } else if (t.suit == 2) {
        int bw = std::max(4, rect.w / 9);
        int xL = rect.x + rect.w * 3 / 10 - bw / 2, xR = rect.x + rect.w * 7 / 10 - bw / 2, xM = cx - bw / 2;
        int bh2 = (rect.h - 24) / 2, bh3 = (rect.h - 28) / 3;

        if (t.val == 1) {
            float sx = rect.w / 46.0f, sy = rect.h / 64.0f;
            auto px = [&](float dx) { return cx + (int)(dx * sx); };
            auto py = [&](float dy) { return cy + (int)(dy * sy); };
            int rHead = std::max(3, (int)(5.5f * std::min(sx, sy)));
            int rBody = std::max(4, (int)(7.5f * std::min(sx, sy)));

            SDL_SetRenderDrawColor(ren, cRed.r, cRed.g, cRed.b, 255);
            for (int w = -3; w <= 3; ++w) {
                SDL_RenderDrawLine(ren, px(w), py(12), px(w - 2), py(22));
                SDL_RenderDrawLine(ren, px(w - 2), py(22), px(w + 1), py(29));
            }
            SDL_SetRenderDrawColor(ren, cGreen.r, cGreen.g, cGreen.b, 255);
            int barThick = std::max(2, (int)(2.2f * sy));
            for (int dy = 0; dy < barThick; ++dy) {
                SDL_RenderDrawLine(ren, px(-17), py(12) + dy, px(17), py(12) + dy);
            }
            int wingThick = std::max(2, (int)(2.5f * sx));
            for (int tOff = 0; tOff < wingThick; ++tOff) {
                SDL_RenderDrawLine(ren, px(-4), py(-6), px(-13) + tOff, py(-3));
                SDL_RenderDrawLine(ren, px(-13) + tOff, py(-3), px(-11) + tOff, py(11));
                SDL_RenderDrawLine(ren, px(-6), py(-3), px(-9) + tOff, py(8));
                SDL_RenderDrawLine(ren, px(3), py(-7), px(14) - tOff, py(-3));
                SDL_RenderDrawLine(ren, px(14) - tOff, py(-3), px(12) - tOff, py(8));
                SDL_RenderDrawLine(ren, px(12) - tOff, py(8), px(3), py(12));
                SDL_RenderDrawLine(ren, px(3), py(-3), px(9) - tOff, py(4));
            }
            SDL_RenderDrawLine(ren, px(-6), py(2), px(6), py(2));
            for (int fx = -4; fx <= 4; fx += 2) {
                SDL_RenderDrawLine(ren, px(fx), py(2), px(fx - 1), py(6));
            }
            drawCircle(ren, px(0), py(10), std::max(2, rBody / 2), cGreen);

            drawCircle(ren, px(-1), py(-11), rHead, cRed);
            drawCircle(ren, px(0), py(-7), rHead, cRed);
            drawCircle(ren, px(-3), py(-18), std::max(2, rHead * 65 / 100), cRed);
            drawCircle(ren, px(2), py(-20), std::max(2, rHead * 75 / 100), cRed);
            drawCircle(ren, px(7), py(-22), std::max(2, rHead * 70 / 100), cRed);
            drawCircle(ren, px(6), py(-16), std::max(2, rHead * 65 / 100), cRed);
            SDL_SetRenderDrawColor(ren, cRed.r, cRed.g, cRed.b, 255);
            for (int b = -2; b <= 1; ++b) {
                SDL_RenderDrawLine(ren, px(-5), py(-12) + b, px(-10), py(-10));
            }
            SDL_RenderDrawLine(ren, px(-5), py(-8), px(-9), py(-7));
            drawCircle(ren, px(-2), py(-11), std::max(2, rHead / 2), {255, 255, 255, 255});
            drawCircle(ren, px(-2), py(-11), std::max(1, rHead / 4), cRed);
        } else if (t.val == 2) {
            auto drawSingleJoint = [&](int bx, int by, int bw0, int bh0, SDL_Color col) {
                int r0 = std::max(2, bw0 / 2);
                int cx0 = bx + bw0 / 2;
                int cy1 = by + r0, cy2 = std::max(cy1, by + bh0 - r0);
                drawCircle(ren, cx0, cy1, r0 + 1, {24, 32, 28, 255});
                drawCircle(ren, cx0, cy2, r0 + 1, {24, 32, 28, 255});
                SDL_SetRenderDrawColor(ren, 24, 32, 28, 255);
                SDL_Rect outR = {cx0 - r0 - 1, cy1, (r0 + 1) * 2 + 1, cy2 - cy1};
                SDL_RenderFillRect(ren, &outR);
                drawCircle(ren, cx0, cy1, r0, col);
                drawCircle(ren, cx0, cy2, r0, col);
                SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
                SDL_Rect inR = {cx0 - r0, cy1, r0 * 2 + 1, cy2 - cy1};
                SDL_RenderFillRect(ren, &inR);
                SDL_SetRenderDrawColor(ren, 255, 255, 255, 195);
                SDL_RenderDrawLine(ren, cx0, cy1, cx0, cy2);
            };
            int thickW = std::max(6, rect.w / 7);
            int unitH = (rect.h - 28) / 2;
            drawSingleJoint(cx - thickW / 2, rect.y + 10, thickW, unitH, cBlue);
            drawSingleJoint(cx - thickW / 2, rect.y + 18 + unitH, thickW, unitH, cGreen);
        } else if (t.val == 3) {
            drawBamboo(ren, xM, rect.y + 10, bw + 1, bh2, cBlue);
            drawBamboo(ren, xL, rect.y + 14 + bh2, bw + 1, bh2, cGreen);
            drawBamboo(ren, xR, rect.y + 14 + bh2, bw + 1, bh2, cGreen);
        } else if (t.val == 4) {
            drawBamboo(ren, xL, rect.y + 10, bw + 1, bh2, cBlue);
            drawBamboo(ren, xR, rect.y + 10, bw + 1, bh2, cGreen);
            drawBamboo(ren, xL, rect.y + 14 + bh2, bw + 1, bh2, cGreen);
            drawBamboo(ren, xR, rect.y + 14 + bh2, bw + 1, bh2, cBlue);
        } else if (t.val == 5) {
            drawBamboo(ren, xL, rect.y + 10, bw, bh2, cGreen);
            drawBamboo(ren, xR, rect.y + 10, bw, bh2, cBlue);
            drawBamboo(ren, xM, cy - bh2 / 2, bw, bh2, cRed);
            drawBamboo(ren, xL, rect.y + 14 + bh2, bw, bh2, cBlue);
            drawBamboo(ren, xR, rect.y + 14 + bh2, bw, bh2, cGreen);
        } else if (t.val == 6) {
            for (int col = 0; col < 3; ++col) {
                int bx = rect.x + rect.w * (col + 1) / 4 - bw / 2;
                drawBamboo(ren, bx, rect.y + 10, bw, bh2, cGreen);
                drawBamboo(ren, bx, rect.y + 14 + bh2, bw, bh2, cGreen);
            }
        } else if (t.val == 7) {
            drawBamboo(ren, xM, rect.y + 8, bw, bh3, cRed);
            for (int col = 0; col < 3; ++col) {
                int bx = rect.x + rect.w * (col + 1) / 4 - bw / 2;
                drawBamboo(ren, bx, rect.y + 12 + bh3, bw, bh3, cGreen);
                drawBamboo(ren, bx, rect.y + 16 + bh3 * 2, bw, bh3, cGreen);
            }
        } else if (t.val == 8) {
            int topY1 = rect.y + rect.h * 14 / 100;
            int topY2 = rect.y + rect.h * 44 / 100;
            int botY1 = rect.y + rect.h * 56 / 100;
            int botY2 = rect.y + rect.h * 86 / 100;
            int col1 = rect.x + rect.w * 24 / 100 - bw / 2;
            int col4 = rect.x + rect.w * 76 / 100 - bw / 2;
            int midL = rect.x + rect.w * 34 / 100;
            int midR = rect.x + rect.w * 66 / 100;
            int hHalf = topY2 - topY1;

            drawBamboo(ren, col1, topY1, bw, hHalf, cGreen);
            drawBamboo(ren, col4, topY1, bw, hHalf, cGreen);
            drawBamboo(ren, col1, botY1, bw, hHalf, cGreen);
            drawBamboo(ren, col4, botY1, bw, hHalf, cGreen);

            auto drawSlant = [&](int x1, int y1, int x2, int y2, SDL_Color col) {
                SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
                for (int dx = -bw / 2; dx <= bw / 2; ++dx) {
                    SDL_RenderDrawLine(ren, x1 + dx, y1, x2 + dx, y2);
                }
            };
            drawSlant(cx - 1, topY1 + 2, midL, topY2 - 2, cGreen);
            drawSlant(cx + 1, topY1 + 2, midR, topY2 - 2, cGreen);
            drawSlant(midL, botY1 + 2, cx - 1, botY2 - 2, cGreen);
            drawSlant(midR, botY1 + 2, cx + 1, botY2 - 2, cGreen);
        } else if (t.val == 9) {
            for (int row = 0; row < 3; ++row) {
                int by = rect.y + 8 + row * (bh3 + 4);
                drawBamboo(ren, rect.x + rect.w / 4 - bw / 2, by, bw, bh3, cBlue);
                drawBamboo(ren, xM, by, bw, bh3, cRed);
                drawBamboo(ren, rect.x + rect.w * 3 / 4 - bw / 2, by, bw, bh3, cGreen);
            }
        }
    } else if (t.suit == 4) {
        std::vector<std::string> fNames = {"春", "夏", "秋", "冬", "梅", "兰", "竹", "菊"};
        int fIdx = std::max(0, std::min(7, t.val - 1));
        int numTag = (fIdx % 4) + 1;
        SDL_Color mainCol = (t.val <= 4) ? cRed : cGreen;
        SDL_Color subCol  = (t.val <= 4) ? cGreen : cRed;

        // 左上角：季节/花名 + 右上角小数字 1~4（完全还原实体花牌角标）
        drawText(ren, fontSmall, fNames.at(fIdx), rect.x + 5, rect.y + 4, cBlack);
        drawText(ren, fontSmall, std::to_string(numTag), rect.x + 24, rect.y + 2, mainCol);

        // 右下占满牌面的古典红绿双色缠枝牡丹纹饰
        int fx = rect.x + rect.w * 56 / 100;
        int fy = rect.y + rect.h * 60 / 100;
        int fr = std::max(6, std::min(rect.w, rect.h) * 28 / 100);
        // 翠绿/朱红枝叶托底
        drawCircle(ren, fx - fr * 65 / 100, fy + fr * 45 / 100, std::max(3, fr * 55 / 100), subCol);
        drawCircle(ren, fx + fr * 55 / 100, fy - fr * 55 / 100, std::max(3, fr * 50 / 100), subCol);
        drawCircle(ren, fx + fr * 45 / 100, fy + fr * 60 / 100, std::max(3, fr * 48 / 100), subCol);
        // 盛开的多瓣牡丹花朵
        for (int p = 0; p < 5; ++p) {
            float ang = p * 1.2566f - 0.3f;
            int px = fx + (int)(std::cos(ang) * (fr * 52 / 100));
            int py = fy + (int)(std::sin(ang) * (fr * 52 / 100));
            drawCircle(ren, px, py, std::max(3, fr * 48 / 100), mainCol);
        }
        drawCircle(ren, fx, fy, std::max(2, fr * 35 / 100), {252, 250, 244, 255});
        drawCircle(ren, fx, fy, std::max(1, fr * 20 / 100), subCol);
    } else {
        if (t.val == 7) {
            int padX = std::max(5, rect.w * 16 / 100), padY = std::max(6, rect.h * 15 / 100);
            SDL_Rect wb = {rect.x + padX, rect.y + padY, std::max(6, rect.w - 2 * padX), std::max(6, rect.h - 2 * padY)};
            SDL_SetRenderDrawColor(ren, cBlue.r, cBlue.g, cBlue.b, 255);
            SDL_RenderDrawRect(ren, &wb);
            SDL_Rect wbMid = {wb.x + 1, wb.y + 1, wb.w - 2, wb.h - 2};
            SDL_RenderDrawRect(ren, &wbMid);
            if (wb.w > 12 && wb.h > 14) {
                SDL_Rect wbIn = {wb.x + 4, wb.y + 4, wb.w - 8, wb.h - 8};
                SDL_RenderDrawRect(ren, &wbIn);
                SDL_RenderDrawLine(ren, wb.x, wb.y, wbIn.x, wbIn.y);
                SDL_RenderDrawLine(ren, wb.x + wb.w - 1, wb.y, wbIn.x + wbIn.w - 1, wbIn.y);
                SDL_RenderDrawLine(ren, wb.x, wb.y + wb.h - 1, wbIn.x, wbIn.y + wbIn.h - 1);
                SDL_RenderDrawLine(ren, wb.x + wb.w - 1, wb.y + wb.h - 1, wbIn.x + wbIn.w - 1, wbIn.y + wbIn.h - 1);
            }
        } else {
            std::vector<std::string> zNames = {"東", "南", "西", "北", "中", "發"};
            SDL_Color zCol = (t.val == 5) ? cRed : ((t.val == 6) ? cGreen : cBlack);
            if (isHandLarge) {
                drawCenteredText(fontBig, zNames.at(t.val - 1), cy - 22, zCol);
                drawCenteredText(fontBig, zNames.at(t.val - 1), cy - 21, zCol);
            } else if (rect.w < 38) {
                drawCenteredText(fontSmall, zNames.at(t.val - 1), cy - 10, zCol);
            } else {
                drawCenteredText(fontBig, zNames.at(t.val - 1), cy - 13, zCol);
            }
        }
    }
}

void drawTileBack3D(SDL_Renderer* ren, SDL_Rect r, int side) {
    if (side == 0) {
        SDL_Rect whiteRim = {r.x, r.y, r.w, 6};
        SDL_SetRenderDrawColor(ren, 245, 245, 235, 255);
        SDL_RenderFillRect(ren, &whiteRim);

        SDL_Rect greenBack = {r.x, r.y + 5, r.w, r.h - 5};
        SDL_SetRenderDrawColor(ren, 22, 145, 78, 255);
        SDL_RenderFillRect(ren, &greenBack);

        SDL_SetRenderDrawColor(ren, 12, 85, 45, 255);
        SDL_RenderDrawRect(ren, &r);
    } else {
        int rimW = 6;
        SDL_Rect whiteRim = (side == 1) ? SDL_Rect{r.x + r.w - rimW, r.y, rimW, r.h} : SDL_Rect{r.x, r.y, rimW, r.h};
        SDL_Rect greenBack = (side == 1) ? SDL_Rect{r.x, r.y, r.w - rimW + 1, r.h} : SDL_Rect{r.x + rimW - 1, r.y, r.w - rimW + 1, r.h};

        SDL_SetRenderDrawColor(ren, 245, 245, 235, 255);
        SDL_RenderFillRect(ren, &whiteRim);
        SDL_SetRenderDrawColor(ren, 22, 145, 78, 255);
        SDL_RenderFillRect(ren, &greenBack);

        SDL_SetRenderDrawColor(ren, 12, 85, 45, 255);
        SDL_RenderDrawRect(ren, &r);
    }
}
void drawSingleDie(SDL_Renderer* ren, int x, int y, int size, int val) {
    SDL_Rect sh = {x + 4, y + 5, size, size};
    SDL_SetRenderDrawColor(ren, 15, 23, 42, 180);
    SDL_RenderFillRect(ren, &sh);

    SDL_Rect box = {x, y, size, size};
    SDL_SetRenderDrawColor(ren, 252, 250, 245, 255);
    SDL_RenderFillRect(ren, &box);
    SDL_SetRenderDrawColor(ren, 217, 119, 6, 255);
    SDL_RenderDrawRect(ren, &box);

    SDL_Color cRed = {220, 38, 38, 255};
    SDL_Color cBlk = {30, 41, 59, 255};
    SDL_Color dotCol = (val == 1 || val == 4) ? cRed : cBlk;
    int r = (val == 1) ? size / 5 : size / 8;

    int cx = x + size / 2, cy = y + size / 2;
    int l = x + size * 28 / 100, ri = x + size * 72 / 100;
    int t = y + size * 28 / 100, b = y + size * 72 / 100;

    if (val == 1 || val == 3 || val == 5) drawCircle(ren, cx, cy, r, dotCol);
    if (val >= 2) { drawCircle(ren, l, t, r, dotCol); drawCircle(ren, ri, b, r, dotCol); }
    if (val >= 4) { drawCircle(ren, ri, t, r, dotCol); drawCircle(ren, l, b, r, dotCol); }
    if (val == 6) { drawCircle(ren, l, cy, r, dotCol); drawCircle(ren, ri, cy, r, dotCol); }
}
int main(int argc, char* argv[]) {
    FILE* fLog = fopen(getSavePath("mahjong_log.txt").c_str(), "w");
    auto logStep = [&](const char* msg) {
        if (fLog) { fprintf(fLog, "%s\n", msg); fflush(fLog); }
    };
    logStep("1: start main");

    loadVolumeConfig();
    saveVolumeConfig();
    loadModeRecords();

#ifdef __SWITCH__
    std::srand((unsigned int)(svcGetSystemTick() ^ std::time(nullptr)));
    romfsInit();
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();
    HidTouchScreenState prevTouch = {0};
#else
    std::srand((unsigned int)std::time(nullptr));
#endif

    struct Confetti {
        float x, y, vx, vy;
        int w, h;
        SDL_Color col;
        float phase;
        float spin;
    };
    std::vector<Confetti> gParticles;
    Uint32 gWinFlashTimer = 0;

    auto spawnWinParticles = [&]() {
        gParticles.clear();
        gWinFlashTimer = SDL_GetTicks();
        std::vector<SDL_Color> cols = (gThemeMode == 1)
            ? std::vector<SDL_Color>{{255, 223, 105, 255}, {245, 185, 65, 255}, {217, 145, 35, 255}, {110, 231, 183, 255}, {254, 243, 199, 255}}
            : std::vector<SDL_Color>{{253, 224, 71, 255}, {248, 113, 113, 255}, {96, 165, 250, 255}, {74, 222, 128, 255}, {251, 146, 60, 255}, {244, 114, 182, 255}};
        for (int i = 0; i < 140; ++i) {
            float angle = -3.14159f * (0.15f + 0.70f * (std::rand() % 100) / 100.0f);
            float speed = 11.0f + (std::rand() % 140) / 10.0f;
            gParticles.push_back({
                640.0f + (std::rand() % 260 - 130),
                320.0f + (std::rand() % 60 - 30),
                std::cos(angle) * speed,
                std::sin(angle) * speed - 7.5f,
                11 + std::rand() % 8,
                8 + std::rand() % 8,
                cols.at(i % cols.size()),
                (float)(std::rand() % 628) / 100.0f,
                0.26f + (float)(std::rand() % 22) / 100.0f
            });
        }
    };
    logStep("3: pad ok");

#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
#endif
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK);
#ifndef __SWITCH__
    SDL_GameControllerEventState(SDL_ENABLE);
    SDL_JoystickEventState(SDL_ENABLE);
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        const char* jName = SDL_JoystickNameForIndex(i);
        std::string jStr = jName ? jName : "";
        if (jStr.find("Accelerometer") != std::string::npos || jStr.find("Sensor") != std::string::npos || jStr.find("Gyro") != std::string::npos) continue;
        if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
        else SDL_JoystickOpen(i);
    }
#endif

    TTF_Init();
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) == 0) {
        Mix_AllocateChannels(16);
        gAudioReady = true;
        logStep("4: sdl audio ok");
    } else {
        gAudioReady = false;
        if (fLog) { fprintf(fLog, "4: audio disabled (safe mute mode): %s\n", Mix_GetError()); fflush(fLog); }
    }
    logStep("4: sdl libs ok");

#ifdef __SWITCH__
    SDL_Window* win = SDL_CreateWindow("Mahjong", 0, 0, 1280, 720, 0);
#elif defined(__ANDROID__)
    SDL_Window* win = SDL_CreateWindow("今晚别想胡", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
#else
    SDL_Window* win = SDL_CreateWindow("今晚别想胡 - PC版", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
#endif
    SDL_Renderer* ren = nullptr;
    if (!win) {
        if (fLog) { fprintf(fLog, "FATAL: SDL_CreateWindow failed: %s\n", SDL_GetError()); fflush(fLog); }
    } else {
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!ren) {
            if (fLog) { fprintf(fLog, "WARN: ACCEL+VSYNC renderer failed (%s), fallback to ACCEL\n", SDL_GetError()); fflush(fLog); }
            ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
        }
        if (!ren) {
            if (fLog) { fprintf(fLog, "WARN: ACCEL renderer failed (%s), fallback to SOFTWARE\n", SDL_GetError()); fflush(fLog); }
            ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        }
        if (!ren) {
            if (fLog) { fprintf(fLog, "FATAL: All renderers failed: %s\n", SDL_GetError()); fflush(fLog); }
        }
    }
    if (ren) {
        SDL_RenderSetLogicalSize(ren, 1280, 720);
        logStep("5: renderer ok");
    }

    std::string bodyFontPath = getAssetPath("font.ttf");
    std::string titleFontPath = getAssetPath("ui_title.ttf");
    {
        FILE* tf = fopen(titleFontPath.c_str(), "rb");
        if (tf) fclose(tf);
        else titleFontPath = "";
    }
#ifdef __APPLE__
    {
        // 1. 招牌大标题优选古风魏碑/楷体（苍劲国潮牌匾质感）
        if (titleFontPath.empty()) {
            std::vector<std::string> titleCands = {
                "/System/Library/Fonts/Supplemental/WeibeiSC-Bold.otf",
                "/Library/Fonts/WeibeiSC-Bold.otf",
                "/System/Library/Fonts/Supplemental/Kaiti.ttc",
                "/System/Library/Fonts/Supplemental/Songti.ttc"
            };
            for (const auto& tc : titleCands) {
                FILE* fp = fopen(tc.c_str(), "rb");
                if (fp) { fclose(fp); titleFontPath = tc; break; }
            }
        }
        // 2. 正文与气泡优选温润圆体/苹方（清晰现代、与麻将雕刻体形成层次反差）
        std::vector<std::string> bodyCands = {
            getAssetPath("ui_body.ttf"), getAssetPath("ui_title.ttf"),
            "/System/Library/Fonts/Supplemental/Kaiti.ttc",
            "/System/Library/Fonts/Supplemental/STYuanti.ttc",
            "/System/Library/Fonts/Supplemental/Songti.ttc",
            "/System/Library/Fonts/PingFang.ttc"
        };
        for (const auto& bc : bodyCands) {
            FILE* fp = fopen(bc.c_str(), "rb");
            if (fp) { fclose(fp); bodyFontPath = bc; break; }
        }
    }
#else
    {
        std::string customBody = getAssetPath("ui_title.ttf");
        FILE* bf = fopen(customBody.c_str(), "rb");
        if (bf) { fclose(bf); bodyFontPath = customBody; }
    }
#endif
#ifdef __ANDROID__
    std::string localFont = getSavePath("font_cache.ttf");
    FILE* fChk = fopen(localFont.c_str(), "rb");
    if (!fChk) {
        SDL_RWops* src = SDL_RWFromFile("font.ttf", "rb");
        if (src) {
            FILE* dst = fopen(localFont.c_str(), "wb");
            if (dst) {
                char buf[32768];
                size_t n;
                while ((n = SDL_RWread(src, buf, 1, sizeof(buf))) > 0) fwrite(buf, 1, n, dst);
                fclose(dst);
            }
            SDL_RWclose(src);
        }
    } else {
        fclose(fChk);
    }
    bodyFontPath = localFont;
#endif
    std::string fontPath = bodyFontPath;
    if (titleFontPath.empty()) titleFontPath = bodyFontPath;

    TTF_Font* fontTitle = TTF_OpenFont(titleFontPath.c_str(), 72);
    TTF_Font* fontBig = TTF_OpenFont(titleFontPath.c_str(), 50);
    TTF_Font* fontSmall = TTF_OpenFont(bodyFontPath.c_str(), 44);
    TTF_Font* fontTag = TTF_OpenFont(bodyFontPath.c_str(), 34);
    TTF_Font* fontCompassSm = TTF_OpenFont(bodyFontPath.c_str(), 26);
    std::string fbPath = getAssetPath("font.ttf");
#ifdef __APPLE__
    for (const char* sysFb : {"/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Hiragino Sans GB.ttc", "/System/Library/Fonts/Supplemental/Songti.ttc"}) {
        FILE* fbp = fopen(sysFb, "rb"); if (fbp) { fclose(fbp); fbPath = sysFb; break; }
    }
#endif
    gFallbackBig = TTF_OpenFont(fbPath.c_str(), 50);
    gFallbackSmall = TTF_OpenFont(fbPath.c_str(), 33);
    gFallbackTag = TTF_OpenFont(fbPath.c_str(), 24);
    TTF_Font* fontTileLg = nullptr;
    TTF_Font* fontTileMd = nullptr;
    TTF_Font* fontBakeLg = nullptr;
    TTF_Font* fontBakeMd = nullptr;
    {
        auto tryLoadTileFont = [&](const std::string& p, int faceIdx) -> bool {
            FILE* fp = fopen(p.c_str(), "rb");
            if (!fp) return false;
            fclose(fp);
            TTF_Font* fLg = TTF_OpenFontIndex(p.c_str(), 33, faceIdx);
            if (!fLg) return false;
            // 严格检测是否包含繁體「萬」(0x842C) 与「發」(0x767C)，纯英文字体自动跳过
            if (!TTF_GlyphIsProvided32(fLg, 0x842C) || !TTF_GlyphIsProvided32(fLg, 0x767C)) {
                TTF_CloseFont(fLg);
                return false;
            }
            fontTileLg = fLg;
            fontTileMd = TTF_OpenFontIndex(p.c_str(), 25, faceIdx);
            fontBakeLg = TTF_OpenFontIndex(p.c_str(), 72, faceIdx);
            fontBakeMd = TTF_OpenFontIndex(p.c_str(), 54, faceIdx);
            return true;
        };

        bool ok = tryLoadTileFont(getAssetPath("mahjong_tile.ttf"), 0);
        if (!ok) ok = tryLoadTileFont(fontPath, 0);
        if (!ok) {
            fontTileLg = TTF_OpenFont(fontPath.c_str(), 33);
            fontTileMd = TTF_OpenFont(fontPath.c_str(), 25);
            fontBakeLg = TTF_OpenFont(fontPath.c_str(), 72);
            fontBakeMd = TTF_OpenFont(fontPath.c_str(), 54);
        }
    }
    {
        std::string glPath = getAssetPath("gl_mahjong.otf");
#ifdef __ANDROID__
        std::string localGl = getSavePath("gl_mahjong_cache.otf");
        FILE* fGlChk = fopen(localGl.c_str(), "rb");
        if (!fGlChk) {
            SDL_RWops* srcGl = SDL_RWFromFile("gl_mahjong.otf", "rb");
            if (srcGl) {
                FILE* dstGl = fopen(localGl.c_str(), "wb");
                if (dstGl) {
                    char buf[32768];
                    size_t n;
                    while ((n = SDL_RWread(srcGl, buf, 1, sizeof(buf))) > 0) fwrite(buf, 1, n, dstGl);
                    fclose(dstGl);
                }
                SDL_RWclose(srcGl);
            }
        } else {
            fclose(fGlChk);
        }
        glPath = localGl;
#endif
        FILE* gfp = fopen(glPath.c_str(), "rb");
        if (gfp) {
            fclose(gfp);
            gGlTileFontHand = TTF_OpenFont(glPath.c_str(), 220);
            gGlTileFontBake = TTF_OpenFont(glPath.c_str(), 260);
            if (fLog) { fprintf(fLog, "INFO: GL-MahjongTile loaded: %s\n", glPath.c_str()); fflush(fLog); }
        }
    }
    logStep("6: font ok");

    auto renderSplash = [&](int progressPct, const std::string& tipText) {
        SDL_SetRenderDrawColor(ren, 12, 48, 28, 255);
        SDL_RenderClear(ren);

        SDL_Rect outerFrame = {36, 36, 1208, 648};
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
        SDL_RenderDrawRect(ren, &outerFrame);
        SDL_Rect innerFrame = {44, 44, 1192, 632};
        SDL_SetRenderDrawColor(ren, 34, 130, 80, 255);
        SDL_RenderDrawRect(ren, &innerFrame);

        drawMahjongTile(ren, fontBig, fontSmall, {3, 1, "东"}, {90, 85, 68, 105}, false, -1);
        drawMahjongTile(ren, fontBig, fontSmall, {3, 5, "中"}, {1122, 85, 68, 105}, true, 1);
        drawMahjongTile(ren, fontBig, fontSmall, {3, 6, "发"}, {90, 530, 68, 105}, false, -1);
        drawMahjongTile(ren, fontBig, fontSmall, {3, 7, "白"}, {1122, 530, 68, 105}, false, 1);

        SDL_Rect emblem = {360, 175, 560, 195};
        SDL_SetRenderDrawColor(ren, 125, 24, 28, 255);
        SDL_RenderFillRect(ren, &emblem);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
        SDL_RenderDrawRect(ren, &emblem);
        SDL_Rect emblemIn = {emblem.x + 6, emblem.y + 6, emblem.w - 12, emblem.h - 12};
        SDL_RenderDrawRect(ren, &emblemIn);

        SDL_Color cGold = {251, 191, 36, 255}, cWhite = {255, 255, 255, 255}, cCyan = {103, 232, 249, 255};
        drawText(ren, fontTitle, "今 晚 别 想 胡", 510, 215, cGold);
        drawText(ren, fontBig, "TONIGHT NO WIN・十大地方麻将合集", 448, 280, cWhite);
        drawText(ren, fontSmall, "2.5D 玉石牌桌 × 真人角色语音 × 跨端全操作", 455, 326, cCyan);

        SDL_Rect barBg = {340, 445, 600, 26};
        SDL_SetRenderDrawColor(ren, 8, 28, 18, 255);
        SDL_RenderFillRect(ren, &barBg);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
        SDL_RenderDrawRect(ren, &barBg);

        int fillW = (594 * std::max(5, std::min(100, progressPct))) / 100;
        SDL_Rect barFg = {barBg.x + 3, barBg.y + 3, fillW, 20};
        SDL_SetRenderDrawColor(ren, 245, 158, 11, 255);
        SDL_RenderFillRect(ren, &barFg);

        drawText(ren, fontSmall, tipText + " (" + std::to_string(progressPct) + "%)", 480, 485, cGold);
        SDL_RenderPresent(ren);
        SDL_Event spEv;
        while (SDL_PollEvent(&spEv)) {}
    };
    renderSplash(15, "正在唤醒牌桌与字体引擎...");

    std::vector<std::string> bgmPaths = {
        getAssetPath("bgm.ogg"), getAssetPath("bgm1.ogg"), getAssetPath("bgm2.ogg"),
        getAssetPath("bgm3.ogg"), getAssetPath("bgm4.ogg"), getAssetPath("bgm5.ogg")
    };
    for (const auto& path : bgmPaths) {
        Mix_Music* m = Mix_LoadMUS(path.c_str());
        if (m) gBgmList.push_back(m);
        SDL_Event bEv;
        while (SDL_PollEvent(&bEv)) {}
    }
    renderSplash(35, "正在加载背景音乐曲库...");
    playRandomBgm();

    gSfxPlay = Mix_LoadWAV(getAssetPath("voices/play.wav").c_str());
    gSfxChi = Mix_LoadWAV(getAssetPath("voices/chi.wav").c_str());
    gSfxPeng = Mix_LoadWAV(getAssetPath("voices/peng.wav").c_str());
    gSfxGang = Mix_LoadWAV(getAssetPath("voices/gang.wav").c_str());
    gSfxHu = Mix_LoadWAV(getAssetPath("voices/hu.wav").c_str());
    gSfxTaunt  = Mix_LoadWAV(getAssetPath("voices/taunt.wav").c_str());
    gSfxRiichi = Mix_LoadWAV(getAssetPath("voices/riichi.wav").c_str());
    gSfxKnock  = Mix_LoadWAV(getAssetPath("voices/knock.wav").c_str());
    gSfxBuhua  = Mix_LoadWAV(getAssetPath("voices/buhua.wav").c_str());
    renderSplash(55, "正在调试吃碰杠胡立体音效...");
    logStep("7: base audio ok");

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    std::vector<SDL_Texture*> aiNormal(6, nullptr), aiWin(6, nullptr), aiLose(6, nullptr);
    for (int id = 0; id < 6; ++id) {
        std::string pfx = "ai" + std::to_string(id);
        aiNormal[id] = IMG_LoadTexture(ren, getAssetPath(pfx + ".png").c_str());
        aiWin[id]    = IMG_LoadTexture(ren, getAssetPath(pfx + "_win.png").c_str());
        aiLose[id]   = IMG_LoadTexture(ren, getAssetPath(pfx + "_lose.png").c_str());
    }
    SDL_Texture* texQrGithub = IMG_LoadTexture(ren, getAssetPath("qrcode_github.png").c_str());
    renderSplash(75, "正在精雕烘焙 2.5D 立体玉石牌面...");

    // 开屏一次性静态烘焙全套 42 种图形牌面 (Android 跳过离屏 RenderTarget 防止部分机型驱动闪退)
    std::map<int, SDL_Texture*> gBakedTiles;
#ifndef __ANDROID__
    for (int s = 0; s <= 4; ++s) {
        int maxV = (s < 3) ? 9 : (s == 3 ? 7 : 8);
        for (int v = 1; v <= maxV; ++v) {
            Tile bt{s, v, makeTileLabel(s, v)};
            for (int hi = 0; hi <= 1; ++hi) {
                SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 44, 60);
                if (tex) {
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(tex, SDL_ScaleModeBest);
                    SDL_SetRenderTarget(ren, tex);
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
                    SDL_RenderClear(ren);
                    drawMahjongTile(ren, fontBig, fontSmall, bt, {0, 0, 44, 54}, hi == 1, 0);
                    SDL_SetRenderTarget(ren, nullptr);
                    gBakedTiles[(s * 100 + v) * 2 + hi] = tex;
                }
            }
        }
        SDL_Event bakeEv;
        while (SDL_PollEvent(&bakeEv)) {}
    }
#endif
    const char* prewarmChars[] = {"1","2","3","4","5","6","7","8","9","0","万","筒","条","东","南","西","北","中","发","白","+","-"};
    for (const char* ch : prewarmChars) {
        drawText(ren, fontBig, ch, -200, -200, {255,255,255,255});
        drawText(ren, fontSmall, ch, -200, -200, {255,255,255,255});
    }
    logStep("8: avatars ok");

    bool inMenu = true;
    bool hasPausedGame = false;
    int menuCursor = 0;
    int detailScroll = 0;
    int gameMode = 0;
    bool showSettings = false;
    bool showRoster = false;
    int rosterCursor = 0;
    std::vector<int> customSeatIds; // 为空时默认随机抽3人；满3人时按指定角色入座
    int settingsCursor = 0;
    bool confirmExitMode = false;
    int menuTopFocus = -1; // -1=玩法卡片区, 0=继续牌局, 1=牌友名册, 2=切换BGM, 3=游戏设置
    int gameTopFocus = -1; // -1=手牌/牌桌区, 0=游戏设置, 1=返回大厅

    std::vector<Tile> wall;
    std::vector<Tile> playerHand;
    std::vector<Meld> playerMelds;
    std::vector<Tile> seatDiscards[4]; // 0=下家, 1=对家, 2=上家, 3=你
    std::vector<Tile> seatFlowers[4];  // 上海敲麻：四家已亮出的花牌
    bool seatKnocked[4] = {false, false, false, false}; // 上海敲麻：四家是否已宣言敲牌
    int lastDiscardSeat = -1;

    struct HandSlapAnim {
        bool active = false;
        int mode = 0; // 0=抓牌打入牌河, 1=摸牌拿起来端详再放入手牌
        int seat = 3;
        Uint32 startTick = 0;
        int startX = 640, startY = 580;
        int targetX = 640, targetY = 360;
        Tile heldTile{0, 1, ""};
        bool hasHeldTile = false;
    } gHandAnim;

    int gLastSelectedCardX = 640;
    int gRecommendedIdx = -1;
 // 记录玩家当前选牌光标的屏幕X坐标

    auto triggerHandDrawPeek = [&](const Tile& drawn) {
        gHandAnim.active = true;
        gHandAnim.mode = 1;
        gHandAnim.seat = 3;
        gHandAnim.startTick = SDL_GetTicks();
        gHandAnim.startX = 740; gHandAnim.startY = 445; // 精准从底部实体牌山抓起牌
        gHandAnim.targetX = gLastSelectedCardX; gHandAnim.targetY = 560;
        gHandAnim.heldTile = drawn;
        gHandAnim.hasHeldTile = true;
    };

    auto triggerHandSlap = [&](int seat, const Tile* cardPtr = nullptr, int fromX = -1) {
        gHandAnim.active = true;
        gHandAnim.mode = 0;
        gHandAnim.seat = seat;
        gHandAnim.startTick = SDL_GetTicks();
        gHandAnim.hasHeldTile = (cardPtr != nullptr);
        if (cardPtr) gHandAnim.heldTile = *cardPtr;

        int sz = (int)seatDiscards[seat].size();
        int idx = std::max(0, sz - 1);
        if (seat == 3) {
            gHandAnim.startX = (fromX > 0) ? fromX : gLastSelectedCardX;
            gHandAnim.startY = 575;
            int c = idx % 8, r = idx / 8;
            gHandAnim.targetX = 530 + c * 31; gHandAnim.targetY = 452 + r * 36;
        } else if (seat == 1) {
            gHandAnim.startX = 640; gHandAnim.startY = 135;
            int c = idx % 8, r = idx / 8;
            gHandAnim.targetX = 530 + (7 - c) * 31; gHandAnim.targetY = 230 - r * 36;
        } else if (seat == 2) {
            gHandAnim.startX = 180; gHandAnim.startY = 290;
            int r = idx % 6, c = idx / 6;
            gHandAnim.targetX = 524 - c * 37; gHandAnim.targetY = 260 + r * 32;
        } else if (seat == 0) {
            gHandAnim.startX = 1100; gHandAnim.startY = 290;
            int r = idx % 6, c = idx / 6;
            gHandAnim.targetX = 752 + c * 37; gHandAnim.targetY = 260 + (5 - r) * 32;
        }
    };
    Tile doraIndicator{0, 1, "1万"};
    Tile actualDora{0, 2, "2万"};
    Tile tjHunTile{0, 1, "1万"}; // 天津麻将：本局万能百搭混儿牌
    Tile ncUpJing{0, 1, "1万"}, ncDnJing{0, 2, "2万"}; // 南昌麻将：上下精

    int playerScore = 30000, roundNum = 1, streakCount = 0;
    int totalWins = 0, totalLosses = 0;
    bool matchOverByBankrupt = false;

    std::vector<AIPlayer> allCharacterPool = {
        {
            0, "甜美辣妹・小桃", "人家今天手气超好的啦~", 30000, {}, {},
            {"哎呀，手滑打错了~", "这张人家不要哦~", "听牌啦听牌啦！"},
            "哈哈！我胡牌啦，给钱给钱！",
            "呜呜，人家点炮输惨了...",
            "吃！顺手牵羊啦~",
            "碰！人家也要凑一对~",
            "开杠！再补一张牌~",
            "敲牌啦！大家小心点炮哦~",
            "讨厌啦，催什么催，等下胡哭你哦~"
        },
        {
            1, "淡定军师・诸葛", "不急，慢慢算牌。", 30000, {}, {},
            {"嗯，稳扎稳打。", "让我想想...", "这把牌面不错。"},
            "承让了，这局我胡牌。",
            "失算了，竟然被你胡了...",
            "妙计，正好成顺。",
            "承让，这张我碰了。",
            "开杠，局势已定。",
            "局势已明，本军师敲牌了。",
            "兵法有云：心浮气躁者必先点炮。"
        },
        {
            2, "暴躁大哥・虎哥", "准备好被我横扫了吗？", 30000, {}, {},
            {"这你都不信！", "快点啦，磨磨蹭蹭的！", "乱打小心点炮哦！"},
            "哈哈哈！老子胡牌了，拿钱来！",
            "可恶！这把居然输给你了！",
            "吃！算你小子识相！",
            "碰！都别跟老子抢！",
            "杠！准备接招吧！",
            "老子敲牌了！谁敢点炮！",
            "喊什么喊！信不信老子一把清一色带走你！"
        },
        {
            3, "傲娇大小姐・莉莉", "哼，本小姐才不会输给你们！", 30000, {}, {},
            {"勉强打这张好了，哼！", "别以为本小姐在放水！", "本小姐离胡牌只差一步！"},
            "哼哼，果然还是本小姐最厉害！",
            "什、什么嘛！这次只是本小姐大意了！",
            "吃！这张牌本小姐收下了！",
            "碰！谁准你们乱丢牌的！",
            "杠！见识一下本小姐的财力吧！",
            "听好了，本小姐现在要敲牌了！",
            "啰嗦死了！本小姐正在优雅地思考呢，哼！"
        },
        {
            4, "算牌老爷子・陈伯", "年轻人，打牌要沉得住气。", 30000, {}, {},
            {"这张牌，池子里可不多喽。", "呵呵，你们年轻人太急躁。", "老头子我也快听牌咯。"},
            "呵呵，姜还是老的辣，胡啦！",
            "哎哟，老眼昏花，看走眼喽...",
            "吃一张，顺顺气。",
            "碰！老夫也来凑个热闹。",
            "开杠！再摸一张好彩头！",
            "老头子敲牌喽，莫要放炮啊。",
            "呵呵，年轻人火气别这么大，小心点炮喽。"
        },
        {
            5, "社恐程序员・阿宅", "这、这局概率算出来能赢...", 30000, {}, {},
            {"按概率论...应该打这张...", "别、别盯着我看，我压力好大...", "听牌了...心跳好快..."},
            "成、成功了！算法验证通过，我胡了！",
            "Bug...绝对是牌运出了严重Bug...",
            "吃、吃一张...谢谢...",
            "碰！对、对不起抢了你的牌...",
            "杠！触发隐藏分支补牌！",
            "那个...我敲牌了...请多指教...",
            "哇啊！别突然大声说话，我CPU要过载了！"
        }
    };

    for (auto& ch : allCharacterPool) {
        ch.lineVoices.assign(ch.lines.size(), nullptr);
    }

    std::vector<AIPlayer> ais = {allCharacterPool[0], allCharacterPool[1], allCharacterPool[2]};

    auto freeAiVoices = [&](AIPlayer& ai) {
        for (auto*& c : ai.lineVoices) { if (c) { Mix_FreeChunk(c); c = nullptr; } }
        if (ai.huVoice)    { Mix_FreeChunk(ai.huVoice);    ai.huVoice = nullptr; }
        if (ai.loseVoice)  { Mix_FreeChunk(ai.loseVoice);  ai.loseVoice = nullptr; }
        if (ai.chiVoice)   { Mix_FreeChunk(ai.chiVoice);   ai.chiVoice = nullptr; }
        if (ai.pengVoice)  { Mix_FreeChunk(ai.pengVoice);  ai.pengVoice = nullptr; }
        if (ai.gangVoice)  { Mix_FreeChunk(ai.gangVoice);  ai.gangVoice = nullptr; }
        if (ai.knockVoice) { Mix_FreeChunk(ai.knockVoice); ai.knockVoice = nullptr; }
        for (int s = 0; s < 4; ++s) {
            for (int v = 1; v <= 9; ++v) {
                if (ai.tileVoices[s][v]) { Mix_FreeChunk(ai.tileVoices[s][v]); ai.tileVoices[s][v] = nullptr; }
            }
        }
    };

    auto shuffleSeatsFromPool = [&]() {
        for (auto& ai : ais) freeAiVoices(ai);
        std::vector<int> idx = {0, 1, 2, 3, 4, 5};
        if ((int)customSeatIds.size() == 3) {
            idx = customSeatIds;
        } else {
            for (int i = 5; i > 0; --i) {
                int j = std::rand() % (i + 1);
                std::swap(idx[i], idx[j]);
            }
        }
        for (int seat = 0; seat < 3; ++seat) {
            ais[seat] = allCharacterPool[idx[seat]];
            ais[seat].lineVoices.assign(ais[seat].lines.size(), nullptr);
        }
    };
    auto loadVoiceSmart = [&](const std::string& relNoExt) -> Mix_Chunk* {
        Mix_Chunk* chk = Mix_LoadWAV(getAssetPath(relNoExt + ".wav").c_str());
        if (!chk) chk = Mix_LoadWAV(getAssetPath(relNoExt + ".ogg").c_str());
        return chk;
    };

    auto playAiActionVoice = [&](AIPlayer& ai, Mix_Chunk*& slot, const std::string& suffix, Mix_Chunk* fallback, bool interrupt = true, int channel = 0) {
        if (!gAudioReady) return;
        if (!slot) {
            slot = loadVoiceSmart("voices/ai" + std::to_string(ai.charId) + "_" + suffix);
            if (!slot && ai.charId >= 3) {
                int voiceAlias = (ai.charId == 3) ? 0 : ((ai.charId == 4) ? 1 : 2);
                slot = loadVoiceSmart("voices/ai" + std::to_string(voiceAlias) + "_" + suffix);
            }
        }
        Mix_Chunk* target = slot ? slot : (fallback ? fallback : gSfxPlay);
        if (target) {
            if (!interrupt && Mix_Playing(channel)) return;
            Mix_HaltChannel(channel);
            Mix_VolumeChunk(target, (gVolVoice * MIX_MAX_VOLUME) / 100);
            Mix_PlayChannel(channel, target, 0);
        }
    };

    Mix_Chunk* gPlayerTileVoices[2][5][10] = {};
    Mix_Chunk* gPlayerActVoices[2][10] = {}; // 0:chi, 1:peng, 2:gang, 3:hu, 4:riichi, 5:knock, 6~9:taunt1~4

    auto playPlayerActionVoice = [&](int actIdx, Mix_Chunk* fallback) {
        if (!gAudioReady || actIdx < 0 || actIdx >= 10) return;
        int gd = (gPlayerGender == 1) ? 1 : 0;
        const char* actKeys[10] = {"chi", "peng", "gang", "hu", "riichi", "knock", "taunt1", "taunt2", "taunt3", "taunt4"};
        if (!gPlayerActVoices[gd][actIdx]) {
            std::string pfx = (gd == 1) ? "voices/p_female_" : "voices/p_male_";
            gPlayerActVoices[gd][actIdx] = loadVoiceSmart(pfx + actKeys[actIdx]);
        }
        Mix_Chunk* target = gPlayerActVoices[gd][actIdx] ? gPlayerActVoices[gd][actIdx] : fallback;
        if (target) playVoice(target, fallback, true);
    };

    auto playDealerTileVoice = [&](const Tile& out) {
        if (!gAudioReady || out.suit < 0 || out.suit > 4 || out.val < 1 || out.val > 9) return;
        int gd = (gPlayerGender == 1) ? 1 : 0;
        std::string sv = std::to_string(out.suit) + "_" + std::to_string(out.val);
        if (!gPlayerTileVoices[gd][out.suit][out.val]) {
            std::string pfx = (gd == 1) ? "voices/p_female_tile_" : "voices/p_male_tile_";
            gPlayerTileVoices[gd][out.suit][out.val] = loadVoiceSmart(pfx + sv);
            if (!gPlayerTileVoices[gd][out.suit][out.val]) {
                gPlayerTileVoices[gd][out.suit][out.val] = loadVoiceSmart("voices/tile_" + sv);
            }
        }
        Mix_Chunk* tv = gPlayerTileVoices[gd][out.suit][out.val];
        if (tv) {
            Mix_HaltChannel(1);
            Mix_VolumeChunk(tv, (gVolVoice * MIX_MAX_VOLUME) / 100);
            Mix_PlayChannel(1, tv, 0);
        }
    };

    auto playAiTileVoice = [&](AIPlayer& ai, const Tile& out) {
        if (!gAudioReady) return;
        playSfx(gSfxPlay);
        if (!ai.tileVoices[out.suit][out.val]) {
            std::string sv = std::to_string(out.suit) + "_" + std::to_string(out.val);
            ai.tileVoices[out.suit][out.val] = loadVoiceSmart("voices/ai" + std::to_string(ai.charId) + "_tile_" + sv);
        }
        Mix_Chunk* tv = ai.tileVoices[out.suit][out.val];
        if (tv) {
            Mix_HaltChannel(1);
            Mix_VolumeChunk(tv, (gVolVoice * MIX_MAX_VOLUME) / 100);
            Mix_PlayChannel(1, tv, 0);
        } else {
            playDealerTileVoice(out);
        }
    };

    renderSplash(100, "牌局准备就绪，祝您大杀四方！");
    playSfx(gSfxPlay);
    SDL_Delay(350);
    logStep("8.5: character voices ok");

    const char* warmTexts[] = {
        "1. 台湾 16 张麻将", "2. 日本 13 张立直", "3. 四川血战到底",
        "4. 广东推倒胡", "5. 四川血流成河", "6. 经典大众麻将",
                "继续牌局", "切换BGM", "音量设置", "游戏设置", "返回大厅", "保存并返回",
        "退出游戏", "再次点击确认退出", "宣言立直 (-1000点)"
    };
    for (const char* wt : warmTexts) {
        drawText(ren, fontBig, wt, -500, -500, {251, 191, 36, 255});
        drawText(ren, fontBig, wt, -500, -500, {255, 255, 255, 255});
        drawText(ren, fontBig, wt, -500, -500, {20, 20, 20, 255});
        drawText(ren, fontSmall, wt, -500, -500, {255, 255, 255, 255});
        SDL_PumpEvents();
    }
    const char* warmWrappedModes[] = {
        "・起手 16 张牌，凑齐 5 组顺刻 + 1 对将眼即可胡牌",
        "・经典台数制：底台、门清、自摸、三元刻、碰碰胡、一色",
        "・支持庄家连庄加台，连庄次数越高结算翻倍越爽快",
        "・初始筹码：50,000 分（任意一家负分即破产结算）",
        "・起手 13 张牌，支持七对子、宝牌指示牌翻倍加成",
        "・门前清听牌时可点击【宣言立直】投入 1000 点拍棒立直",
        "・支持一发、断幺九、役牌、满贯、跳满、倍满至累计役满",
        "・初始点数：50,000 点（负分击飞结束比赛）",
        "・108 张纯万筒条（无字牌），开局必须选定一门定缺花色",
        "・支持刮风下雨（明暗杠实时收税）、暗七对、清一色、带根加番",
        "・一家胡牌不散场，直到三家胡牌或摸光牌墙才结束本局！",
        "・初始筹码：50,000 分（负分破产结算）",
        "・起手 13 张快节奏规则（可碰可杠不可吃），支持七对子、混/清一色",
        "・每次胡牌后自动从牌墙尾部翻开 4 张【买马牌】",
        "・翻出 1、5、9 或东风即算中马，每中 1 马总倍数直接叠加！",
        "・108 张万筒条，开局定缺、刮风下雨实时收税",
        "・胡牌后不离场，自动进入托管摸切并支持无限次连续胡牌！",
        "・直到整副牌墙全部摸光才进行最终总算账，极度刺激！",
        "・136 张全国通用标准规则，支持吃牌、碰牌、明暗杠与七对子",
        "・无起胡番数限制，平胡、门清、箭刻、碰碰胡、清一色经典算番",
        "・规则直观易上手，适合全家老少随时开一局休闲娱乐",
        "・112 张极速牌局：108 张万筒条 + 4 张【红中】万能百搭赖子",
        "・红中可替代任意一张牌凑顺刻或七对子（不可打出，起手4红中天胡）",
        "・仅限自摸胡牌，胡牌后自动翻开 4 张奖马牌（1/5/9及红中中马翻倍）",
        "・144 张全副牌（含春夏秋冬梅兰竹菊 8 张花牌），摸花自动补牌",
        "・独创【敲牌报听】机制：听牌后点击宣言敲牌锁定手牌，无敲不胡",
        "・底花 1 花起算，叠加门清、自摸、清一色与补花，设 20 花勒子封顶",
        "・136 张全副牌，开局翻出指示牌，下一张即为本局万能【混儿牌】",
        "・支持天津招牌大胡：捉五魁(单吊五万)、混儿吊、一条龙、本混儿龙",
        "・没混儿硬胡翻倍，自摸、杠开、清一色、碰碰胡全番型倍数叠加",
        "・136 张全副牌，开局翻出指示牌顺推【上精、下精】双万能百搭赖子",
        "・支持江西招牌规则：德国(无精硬胡翻倍)、精吊(单吊精牌)、十三烂",
        "・持精亮分(正精2分/副精1分)，满5精触发【冲关】精分直接翻倍！"
    };
    for (const char* ww : warmWrappedModes) {
        drawTextWrapped(ren, fontSmall, ww, -600, -600, 520, {255, 255, 255, 255});
        drawTextWrapped(ren, fontSmall, ww, -600, -600, 520, {251, 191, 36, 255});
        SDL_Event wEv; while (SDL_PollEvent(&wEv)) {}
    }
    auto drawSettingsOverlay = [&]() {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(ren, 10, 36, 22, 255);
        SDL_RenderClear(ren);

        SDL_Rect box = {190, 105, 900, 510};
        SDL_SetRenderDrawColor(ren, 16, 52, 34, 252);
        SDL_RenderFillRect(ren, &box);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
        SDL_RenderDrawRect(ren, &box);
        SDL_Rect boxIn = {box.x + 4, box.y + 4, box.w - 8, box.h - 8};
        SDL_RenderDrawRect(ren, &boxIn);

        SDL_Color cGold = {251, 191, 36, 255}, cWhite = {255, 255, 255, 255};
        SDL_Color cCyan = {103, 232, 249, 255}, cDark = {20, 20, 20, 255};

        drawText(ren, fontTitle, "游戏综合设置与官方正版认证", box.x + 235, box.y + 18, cGold);
        drawText(ren, fontSmall, "方向键选项目 / 调音量(实时自动保存) | 触屏或鼠标直接点击操作", box.x + 195, box.y + 64, cCyan);

        SDL_SetRenderDrawColor(ren, 52, 145, 92, 255);
        SDL_RenderDrawLine(ren, box.x + 25, box.y + 96, box.x + box.w - 25, box.y + 96);

        std::vector<std::string> labels = {"背景音乐 (BGM)", "角色语音 (AI配音)", "打牌音效 (吃碰杠)", "牌桌主题皮肤", "我的形象(手部)", "出牌节奏(速度)", "智能出牌推荐"};
        std::vector<int> vals = {gVolBgm, gVolVoice, gVolSfx, gThemeMode, gPlayerGender, gPlaySpeedMode, gEnableDiscardHint};

        for (int i = 0; i < 7; ++i) {
            int rowY = box.y + 102 + i * 47;
            bool sel = (settingsCursor == i);
            SDL_Rect rowRect = {box.x + 30, rowY, 470, 42};
            SDL_SetRenderDrawColor(ren, sel ? 254 : 24, sel ? 240 : 75, sel ? 138 : 48, 255);
            SDL_RenderFillRect(ren, &rowRect);
            if (sel) {
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
                SDL_RenderDrawRect(ren, &rowRect);
            }
            drawText(ren, fontBig, labels[i], rowRect.x + 14, rowRect.y + 10, sel ? cDark : cWhite);

            if (i < 3) {
                SDL_Rect barBg = {rowRect.x + 225, rowRect.y + 14, 165, 18};
                SDL_SetRenderDrawColor(ren, 10, 30, 20, 255);
                SDL_RenderFillRect(ren, &barBg);
                SDL_Rect barFg = {barBg.x + 2, barBg.y + 2, (161 * vals[i]) / 100, 14};
                SDL_SetRenderDrawColor(ren, sel ? 22 : 251, sel ? 163 : 191, sel ? 74 : 36, 255);
                SDL_RenderFillRect(ren, &barFg);
                drawText(ren, fontBig, std::to_string(vals[i]) + "%", barBg.x + 175, rowRect.y + 10, sel ? cDark : cGold);
            } else {
                std::string optTxt = "";
                SDL_Color optCol = cGold;
                if (i == 3) { optTxt = (gThemeMode == 1) ? "新中式紫檀玉璧" : "经典翡翠绿桌"; optCol = sel ? cDark : cGold; }
                else if (i == 4) { optTxt = (gPlayerGender == 1) ? "女侠 (翡翠玉手)" : "少侠 (白玉扳指)"; optCol = sel ? cDark : cCyan; }
                else if (i == 5) { optTxt = (gPlaySpeedMode == 0) ? "长辈慢速 (2.3s)" : ((gPlaySpeedMode == 2) ? "极速出牌 (0.9s)" : "标准从容 (1.5s)"); optCol = sel ? cDark : cGold; }
                else { optTxt = (gEnableDiscardHint == 1) ? "开启 (显示【荐】)" : "关闭 (纯粹手打)"; optCol = sel ? cDark : (gEnableDiscardHint == 1 ? cCyan : cGold); }

                int tw = 0, th = 0;
                TTF_SizeUTF8(fontBig, optTxt.c_str(), &tw, &th); tw /= 2; th /= 2;
                int centerX = rowRect.x + 340;
                int midY = rowRect.y + rowRect.h / 2;
                int leftTriX = rowRect.x + 218;
                int rightTriX = rowRect.x + rowRect.w - 14;

                auto drawSolidTri = [&](float x1, float y1, float x2, float y2, float x3, float y3, SDL_Color col) {
                    SDL_Vertex v[3] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}};
                    SDL_RenderGeometry(ren, nullptr, v, 3, nullptr, 0);
                };
                // 左右硬件绘制实心三角形（锐利饱满，100% 跨平台零缺字）
                drawSolidTri((float)leftTriX, (float)midY, (float)(leftTriX + 10), (float)(midY - 7), (float)(leftTriX + 10), (float)(midY + 7), optCol);
                drawSolidTri((float)rightTriX, (float)midY, (float)(rightTriX - 10), (float)(midY - 7), (float)(rightTriX - 10), (float)(midY + 7), optCol);
                drawText(ren, fontBig, optTxt, centerX - tw / 2, rowRect.y + 10, optCol);
            }
        }

        // 右侧栏：正版作者说明与 GitHub 二维码容错展示框
        SDL_Rect infoBox = {box.x + 520, box.y + 115, 355, 305};
        SDL_SetRenderDrawColor(ren, 12, 42, 26, 255);
        SDL_RenderFillRect(ren, &infoBox);
        SDL_SetRenderDrawColor(ren, 52, 168, 105, 255);
        SDL_RenderDrawRect(ren, &infoBox);

        drawText(ren, fontBig, "★ 官方正版开源认证 ★", infoBox.x + 50, infoBox.y + 10, cGold);
        drawTextWrapped(ren, fontSmall,
                        "原作者：凡哥造游记\n本作完全免费开源、无广告内购。扫码或访问仓库获取最新更新：",
                        infoBox.x + 18, infoBox.y + 44, infoBox.w - 36, cWhite);

        SDL_Rect qrFrame = {infoBox.x + 107, infoBox.y + 128, 140, 140};
        if (texQrGithub) {
            SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
            SDL_RenderFillRect(ren, &qrFrame);
            SDL_Rect qrImg = {qrFrame.x + 6, qrFrame.y + 6, qrFrame.w - 12, qrFrame.h - 12};
            SDL_RenderCopy(ren, texQrGithub, nullptr, &qrImg);
        } else {
            SDL_SetRenderDrawColor(ren, 20, 65, 42, 255);
            SDL_RenderFillRect(ren, &qrFrame);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &qrFrame);
            drawText(ren, fontSmall, "GitHub 仓库", qrFrame.x + 22, qrFrame.y + 44, cGold);
            drawText(ren, fontSmall, "(二维码待放入)", qrFrame.x + 10, qrFrame.y + 72, cCyan);
        }
        std::string repoUrl = "https://github.com/Fange-AI-Dev/switch-mahjong";
        TTF_Font* rf = fontTag ? fontTag : fontSmall;
        int repoW = 0, repoH = 0;
        TTF_SizeUTF8(rf, repoUrl.c_str(), &repoW, &repoH); repoW /= 2; repoH /= 2;
        drawText(ren, rf, repoUrl, infoBox.x + std::max(10, (infoBox.w - repoW) / 2), infoBox.y + 277, cCyan);

        // 底部双按钮并排：左侧【退出游戏】(cursor=4) + 右侧【保存并返回】(cursor=3)
        bool selExit = (settingsCursor == 8);
        SDL_Rect btnExit = {box.x + 85, box.y + 438, 340, 52};
        SDL_SetRenderDrawColor(ren, confirmExitMode ? 220 : (selExit ? 185 : 120), confirmExitMode ? 38 : 28, confirmExitMode ? 38 : 28, 255);
        SDL_RenderFillRect(ren, &btnExit);
        SDL_SetRenderDrawColor(ren, selExit ? 254 : 251, selExit ? 240 : 191, selExit ? 138 : 36, 255);
        SDL_RenderDrawRect(ren, &btnExit);
        if (selExit) {
            SDL_Rect exOut = {btnExit.x - 3, btnExit.y - 3, btnExit.w + 6, btnExit.h + 6};
            SDL_RenderDrawRect(ren, &exOut);
        }
        std::string exitTxt = confirmExitMode ? "确认退出？再次点击立即退出" : "退出游戏";
        drawText(ren, fontBig, exitTxt, btnExit.x + (confirmExitMode ? 24 : 122), btnExit.y + 12, cWhite);

        bool selSave = (settingsCursor == 7);
        SDL_Rect btnCloseSet = {box.x + 475, box.y + 438, 340, 52};
        SDL_SetRenderDrawColor(ren, selSave ? 34 : 21, selSave ? 197 : 128, selSave ? 94 : 61, 255);
        SDL_RenderFillRect(ren, &btnCloseSet);
        SDL_SetRenderDrawColor(ren, selSave ? 254 : 251, selSave ? 240 : 191, selSave ? 138 : 36, 255);
        SDL_RenderDrawRect(ren, &btnCloseSet);
        if (selSave) {
            SDL_Rect svOut = {btnCloseSet.x - 3, btnCloseSet.y - 3, btnCloseSet.w + 6, btnCloseSet.h + 6};
            SDL_RenderDrawRect(ren, &svOut);
        }
        drawText(ren, fontBig, "保存并返回", btnCloseSet.x + 110, btnCloseSet.y + 12, cWhite);
    };

    int cursor = 0, turn = 3, phase = 0; // phase: 0=玩家出牌 1=AI思考 2=玩家抢牌 3=本局总结算 4=四川开局定缺选择
    Tile lastDiscard{0, 1, ""};
    int lastDiscardFrom = -1;
    bool justDidGang = false, justChiOrPeng = false, pendingPlayerDraw = false, aiSkipDrawNextTurn = false, playerRiichiDeclared = false, playerIppatsu = false, hasWinPanel = false;
    bool lastWinIsSelfDraw = false;
    bool showWallReview = false;
    bool hideWinPanelForReview = false;
    WinResult lastWinResult{3, "本局流局结算", "牌墙已摸完", {0, 0, 0, 0}, {}, 0};
    std::vector<std::string> xuezhanLogs;
    std::vector<int> voidSuit = {-1, -1, -1, -1};
    std::vector<bool> hasWonSeat = {false, false, false, false};
    int dingQueCursor = 0;
    std::vector<int> roundStartScores = {30000, 30000, 30000, 30000};
        int chiCursor = 0;
        int dealerSeat = 3;          // 当前庄家座位: 0=下家, 1=对家, 2=上家, 3=你
    bool playerXueliuAuto = false;
    bool aiXueliuAuto[3] = {false, false, false};
    bool singleWaitAuto = false; // 血流成河首胡后开启全自动摸切连胡
    int dice1 = 1, dice2 = 6;
    Uint32 diceAnimStart = 0;
    bool diceNeedPickDealer = false;

    bool optHu = false, optGang = false, optPeng = false;
    bool hideSelfActionBtn = false;
    int reactBtnCursor = 0; // 抢牌双按钮焦点：0=左侧动作(胡/杠/碰/吃), 1=右侧取消/过
    int selfBtnFocus = -1;  // 自己回合双按钮焦点：-1=未聚焦, 0=左侧(自摸/暗杠/加杠), 1=右侧(取消/过)
    int winBtnFocus = 1, winLogScroll = 0;    // 结算面板焦点：0=查看牌山复盘, 1=下一局/继续(默认)
    std::vector<std::pair<int, int>> optChis;
    std::string statusMsg = "";
    Uint32 aiTimer = 0;

    auto suitNameCN = [&](int s) -> std::string {
        if (s == 0) return "万";
        if (s == 1) return "筒";
        if (s == 2) return "条";
        return "";
    };

    auto hasVoidTiles = [&](const std::vector<Tile>& h, int vSuit) -> bool {
        if (vSuit < 0) return false;
        for (const auto& t : h) if (t.suit == vSuit) return true;
        return false;
    };
auto canSeatWin = [&](const std::vector<Tile>& h, bool allow7) -> bool {
    if (gameMode == 6) return canWinWithLaizi(h, 3, 5);
    if (gameMode == 8) return canWinWithLaizi(h, tjHunTile.suit, tjHunTile.val);
    if (gameMode == 9) return canWinWithDualLaizi(h, ncUpJing.suit, ncUpJing.val, ncDnJing.suit, ncDnJing.val);
    return canWinShape(h, allow7, true);
};
    auto activeUnwonCount = [&]() -> int {
        int c = 0;
        for (int i = 0; i < 4; ++i) if (!hasWonSeat.at(i)) c++;
        return c;
    };

    auto nextActiveSeat = [&](int cur) -> int {
        for (int step = 1; step <= 4; ++step) {
            int s = (cur + step) % 4;
            if (!hasWonSeat.at(s)) return s;
        }
        return (cur + 1) % 4;
    };

    auto applySichuanGangMoney = [&](int seat, bool isAnGang) {
        if (gameMode != 2 && gameMode != 4) return;
        int unit = isAnGang ? 600 : 300;
        int gain = 0;
        for (int i = 0; i < 4; ++i) {
            if (i != seat && !hasWonSeat.at(i)) {
                if (i == 3) playerScore -= unit;
                else ais.at(i).score -= unit;
                gain += unit;
            }
        }
        if (seat == 3) playerScore += gain;
        else ais.at(seat).score += gain;
        std::string who = (seat == 3) ? "你" : ais.at(seat).name;
        xuezhanLogs.push_back((isAnGang ? "【下雨】" : "【刮风】") + who + " 开杠收税 +" + std::to_string(gain));
        if (gameMode >= 0 && gameMode < 12) {
            gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), roundNum, streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
            saveModeRecords();
        }
    };

    auto removeOneTile = [&](std::vector<Tile>& h, int suit, int val) {
        for (auto it = h.begin(); it != h.end(); ++it) {
            if (it->suit == suit && it->val == val) { h.erase(it); return; }
        }
    };
    auto drawWithFlowerReplace = [&](std::vector<Tile>& h, int seat) -> bool {
        while (!wall.empty()) {
            Tile t = wall.back();
            wall.pop_back();
            if (gameMode == 7 && t.suit == 4) {
                seatFlowers[seat].push_back(t);
                playVoice(gSfxBuhua, gSfxPlay, false);
                continue;
            }
            h.push_back(t);
            return true;
        }
        return false;
    };
    auto markRiverHuTile = [&](int fromSeat, int bySeat) {
        if (fromSeat >= 0 && fromSeat < 4 && !seatDiscards[fromSeat].empty()) {
            seatDiscards[fromSeat].back().huBySeat = bySeat;
        }
    };

    auto handleSeatWin = [&](WinResult res, bool isSelfDraw, int loserSeat) {
        if (!isSelfDraw && loserSeat >= 0) markRiverHuTile(loserSeat, res.winnerSeat);
        lastWinIsSelfDraw = isSelfDraw;
        spawnWinParticles();
        for (int s = 0; s < 3; ++s) {
            auto& h = ais.at(s).hand;
            if (h.size() > 1) {
                if (res.winnerSeat == s && h.size() % 3 == 2) std::sort(h.begin(), h.end() - 1);
                else std::sort(h.begin(), h.end());
            }
        }
        if (gameMode != 2 && gameMode != 4) {
            int sumLoss = 0;
            for (int i = 0; i < 4; ++i) {
                if (i != res.winnerSeat && res.scoreDeltas.at(i) < 0) sumLoss += -res.scoreDeltas.at(i);
            }
            if (sumLoss > 0 && res.scoreDeltas.at(res.winnerSeat) <= 0) {
                res.scoreDeltas.at(res.winnerSeat) = sumLoss;
            }
            lastWinResult = res;
            for (int i = 0; i < 3; ++i) ais.at(i).score += res.scoreDeltas.at(i);
            playerScore += res.scoreDeltas.at(3);
                        if (res.winnerSeat == dealerSeat) {
                streakCount++;
            } else {
                streakCount = 0;
                dealerSeat = (dealerSeat + 1) % 4;
            }
            if (res.scoreDeltas.at(3) > 0) totalWins++;
            else if (res.scoreDeltas.at(3) < 0) totalLosses++;

            bool anyBroke = (playerScore <= 0 || ais.at(0).score <= 0 || ais.at(1).score <= 0 || ais.at(2).score <= 0);
            if (anyBroke) {
                matchOverByBankrupt = true;
                lastWinResult.title = "【破产打飞・比赛清盘】";
                statusMsg = "有玩家分数跌破 0 分破产打飞！查看最终排名，点击【重新开始比赛】";
            } else {
                statusMsg = "第 " + std::to_string(roundNum) + " 局结束！按(R)下一局 | (-)回大厅";
            }
            if (gameMode >= 0 && gameMode < 12) {
                gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), roundNum, streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
                saveModeRecords();
            }
            hasWinPanel = true; winBtnFocus = 1;
            phase = 3;
            return;
        }

        int w = res.winnerSeat;
        int totalWin = 0;
        if (isSelfDraw) {
            int eachPay = std::abs(res.scoreDeltas.at((w + 1) % 4));
            for (int i = 0; i < 4; ++i) {
                if (i != w && !hasWonSeat.at(i)) {
                    if (i == 3) playerScore -= eachPay;
                    else ais.at(i).score -= eachPay;
                    totalWin += eachPay;
                }
            }
        } else if (loserSeat >= 0) {
            int pay = std::abs(res.scoreDeltas.at(loserSeat));
            if (loserSeat == 3) playerScore -= pay;
            else ais.at(loserSeat).score -= pay;
            totalWin = pay;
        }
        if (w == 3) playerScore += totalWin;
        else ais.at(w).score += totalWin;

        if (gameMode == 2) hasWonSeat.at(w) = true;
        if (gameMode == 4) { if (w == 3) playerXueliuAuto = true; else if (w >= 0 && w < 3) aiXueliuAuto[w] = true; }
        xuezhanLogs.push_back(res.title + " (+" + std::to_string(totalWin) + ") [" + res.details + "]");

        bool anyBrokeMid = (playerScore <= 0 || ais.at(0).score <= 0 || ais.at(1).score <= 0 || ais.at(2).score <= 0);
        if (anyBrokeMid || (gameMode == 2 && activeUnwonCount() <= 1) || wall.empty()) {
            lastWinResult = res;
            std::string mTag = (gameMode == 4) ? "四川血流成河" : "四川血战到底";
            lastWinResult.title = mTag + "・本局总结算 (共 " + std::to_string(xuezhanLogs.size()) + " 次胡/杠)";
            lastWinResult.details = xuezhanLogs.back();
            if (hasWonSeat.at(3) || playerScore >= 30000) totalWins++;
            else totalLosses++;

            bool anyBroke = (playerScore <= 0 || ais.at(0).score <= 0 || ais.at(1).score <= 0 || ais.at(2).score <= 0);
            if (anyBroke) {
                matchOverByBankrupt = true;
                lastWinResult.title = "【破产打飞・" + mTag + "清盘】";
                statusMsg = "有玩家分数跌破 0 分破产打飞！查看最终排名，点击【重新开始比赛】";
            } else {
                statusMsg = mTag + "第 " + std::to_string(roundNum) + " 局结束！按(R)下一局 | (-)回大厅";
            }
            if (gameMode >= 0 && gameMode < 12) {
                gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), roundNum, streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
                saveModeRecords();
            }
            hasWinPanel = true; winBtnFocus = 1;
            phase = 3;
        } else {
            if (!isSelfDraw) {
                if (w == 3) {
                    removeOneTile(playerHand, lastDiscard.suit, lastDiscard.val);
                    std::sort(playerHand.begin(), playerHand.end());
                } else {
                    removeOneTile(ais.at(w).hand, lastDiscard.suit, lastDiscard.val);
                }
            } else {
                if (w == 3) {
                    size_t minKeep = (playerMelds.size() <= 4) ? (13 - playerMelds.size() * 3) : 1;
                    if (playerHand.size() > minKeep) playerHand.pop_back();
                    std::sort(playerHand.begin(), playerHand.end());
                } else {
                    size_t minKeep = (ais.at(w).melds.size() <= 4) ? (13 - ais.at(w).melds.size() * 3) : 1;
                    if (ais.at(w).hand.size() > minKeep) ais.at(w).hand.pop_back();
                }
            }
            // 强制铁律校验：血流/血战胡牌后，手牌必须严格等于 13 - 副露数*3（否则会因多1张牌而每轮无限报自摸！）
            if (w == 3) {
                size_t expectedStandCnt = (playerMelds.size() <= 4) ? (13 - playerMelds.size() * 3) : 1;
                while (playerHand.size() > expectedStandCnt) playerHand.pop_back();
                std::sort(playerHand.begin(), playerHand.end());
            } else if (w >= 0 && w < 3) {
                size_t aiExpected = (ais.at(w).melds.size() <= 4) ? (13 - ais.at(w).melds.size() * 3) : 1;
                while (ais.at(w).hand.size() > aiExpected) ais.at(w).hand.pop_back();
                std::sort(ais.at(w).hand.begin(), ais.at(w).hand.end());
            }

            if (gameMode >= 0 && gameMode < 12) {
                gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), roundNum, streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
                saveModeRecords();
            }
            justChiOrPeng = true;
            int nxt = nextActiveSeat(w);
            statusMsg = res.title + (gameMode == 4 ? "！血流继续连胡，轮到下一家..." : "！血战继续，轮到下一家...");
            turn = nxt;
            phase = 1;
            aiTimer = SDL_GetTicks() + 600;
        }
    };

    auto updatePlayerDiscardHint = [&]() {
        gRecommendedIdx = -1;
        if (!playerHand.empty()) {
            if (gEnableDiscardHint == 1) {
                int lS = (gameMode == 6) ? 3 : ((gameMode == 8) ? tjHunTile.suit : ((gameMode == 9) ? ncUpJing.suit : -1));
                int lV = (gameMode == 6) ? 5 : ((gameMode == 8) ? tjHunTile.val  : ((gameMode == 9) ? ncUpJing.val  : -1));
                gRecommendedIdx = pickAIDiscard(playerHand, (gameMode == 2 || gameMode == 4) ? voidSuit.at(3) : -1, lS, lV);
                cursor = std::max(0, std::min((int)playerHand.size() - 1, gRecommendedIdx));
            } else {
                cursor = (int)playerHand.size() - 1;
            }
        } else {
            cursor = 0;
        }
    };

    auto playerDrawAndEnterTurn = [&](bool fromGang) {
        hideSelfActionBtn = false;
        selfBtnFocus = -1;
        size_t baseStand = (gameMode == 0) ? 16 : 13;
        size_t expStand = (playerMelds.size() * 3 < baseStand) ? (baseStand - playerMelds.size() * 3) : 1;
        while (playerHand.size() > expStand) playerHand.pop_back();
        if (!drawWithFlowerReplace(playerHand, 3)) {
            phase = 3;
            hasWinPanel = true; winBtnFocus = 1;
            if ((gameMode == 2 || gameMode == 4) && !xuezhanLogs.empty()) {
                lastWinResult = {3, std::string(gameMode == 4 ? "四川血流成河" : "四川血战到底") + "・牌墙摸完总结算", xuezhanLogs.back(), {0, 0, 0, 0}, {}, 0};
            } else {
                for (int s = 0; s < 3; ++s) std::sort(ais.at(s).hand.begin(), ais.at(s).hand.end());
                lastWinResult = {3, "本局流局结算", "牌墙已全部摸完，无人胡牌", {0, 0, 0, 0}, {}, 0};
            }
            if (gameMode >= 0 && gameMode < 12) { gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), roundNum, streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId}; saveModeRecords(); }
            statusMsg = "流局！牌堆已摸完，按(R)继续下一局";
            return;
        }
        cursor = std::max(0, (int)playerHand.size() - 1);
        gRecommendedIdx = -1;
        if (!playerHand.empty()) {
            if (gEnableDiscardHint == 1) {
                int lS = (gameMode == 6) ? 3 : ((gameMode == 8) ? tjHunTile.suit : ((gameMode == 9) ? ncUpJing.suit : -1));
                int lV = (gameMode == 6) ? 5 : ((gameMode == 8) ? tjHunTile.val  : ((gameMode == 9) ? ncUpJing.val  : -1));
                gRecommendedIdx = pickAIDiscard(playerHand, (gameMode == 2 || gameMode == 4) ? voidSuit.at(3) : -1, lS, lV);
                cursor = std::max(0, std::min((int)playerHand.size() - 1, gRecommendedIdx));
            } else {
                cursor = (int)playerHand.size() - 1;
            }
        }
        if (!playerHand.empty()) triggerHandDrawPeek(playerHand.back());
        turn = 3; phase = 0; justDidGang = fromGang; justChiOrPeng = false;
        bool allow7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
        bool noVoidLeft = !hasVoidTiles(playerHand, voidSuit.at(3));
        if (playerRiichiDeclared || (gameMode == 7 && seatKnocked[3])) {
            bool isKnock = (gameMode == 7 && seatKnocked[3]);
            if (canSeatWin(playerHand, allow7)) {
                statusMsg = isKnock ? "★敲牌自摸！请点击【自摸胡！】确认胡牌" : "★立直自摸！请点击【自摸胡！】确认胡牌";
            } else {
                statusMsg = isKnock ? "(已敲牌锁定) 正在自动托管摸切，等待胡牌..." : "(立直中) 正在自动托管摸切，等待荣和/自摸...";
            }
        } else if ((gameMode == 2 || gameMode == 4) && !noVoidLeft) {
            statusMsg = "(四川定缺:缺" + suitNameCN(voidSuit.at(3)) + ") 请优先打出【" + suitNameCN(voidSuit.at(3)) + "】字牌！";
        } else {
            statusMsg = "你的回合：点击选牌，再点打出";
            for (const auto& m : playerMelds) {
                if (m.type == 1 && hasTileVal(playerHand, m.tiles.at(0).suit, m.tiles.at(0).val)) {
                    statusMsg += " | ★可加杠【" + m.tiles.at(0).label + "】";
                    break;
                }
            }
            if (noVoidLeft && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) {
                statusMsg += " | ★可自摸胡牌！";
                selfBtnFocus = 0;
            }
        }
        if (noVoidLeft && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) {
            selfBtnFocus = 0; // 自动将金色焦点锁定在【自摸胡！】按钮，防止误按打出胡牌张
        }
    };

    auto startNewGame = [&](bool resetAll) {
        hasPausedGame = false;
        int startChips = 30000;
        int initTiles = (gameMode == 0) ? 16 : 13;
        if (resetAll || matchOverByBankrupt) {
            bool hasSavedSeats = (!matchOverByBankrupt && gameMode >= 0 && gameMode < 12 &&
                                  gModeSaves[gameMode].c0 >= 0 && gModeSaves[gameMode].c0 < 6 &&
                                  gModeSaves[gameMode].c1 >= 0 && gModeSaves[gameMode].c1 < 6 &&
                                  gModeSaves[gameMode].c2 >= 0 && gModeSaves[gameMode].c2 < 6);
            if (hasSavedSeats) {
                for (auto& ai : ais) freeAiVoices(ai);
                int savedIds[3] = {gModeSaves[gameMode].c0, gModeSaves[gameMode].c1, gModeSaves[gameMode].c2};
                for (int s = 0; s < 3; ++s) {
                    ais[s] = allCharacterPool[savedIds[s]];
                    ais[s].lineVoices.assign(ais[s].lines.size(), nullptr);
                }
            } else {
                shuffleSeatsFromPool();
            }
            for (auto& ai : ais) {
                std::string pfx = "voices/ai" + std::to_string(ai.charId) + "_";
                if (!ai.huVoice)    ai.huVoice    = Mix_LoadWAV(getAssetPath(pfx + "hu.wav").c_str());
                if (!ai.loseVoice)  ai.loseVoice  = Mix_LoadWAV(getAssetPath(pfx + "lose.wav").c_str());
                if (!ai.chiVoice)   ai.chiVoice   = Mix_LoadWAV(getAssetPath(pfx + "chi.wav").c_str());
                if (!ai.pengVoice)  ai.pengVoice  = Mix_LoadWAV(getAssetPath(pfx + "peng.wav").c_str());
                if (!ai.gangVoice)  ai.gangVoice  = Mix_LoadWAV(getAssetPath(pfx + "gang.wav").c_str());
                if (!ai.knockVoice) ai.knockVoice = Mix_LoadWAV(getAssetPath(pfx + "knock.wav").c_str());
            }
            dealerSeat = 3; diceNeedPickDealer = true;
            if (!matchOverByBankrupt && gameMode >= 0 && gameMode < 12 && gModeSaves[gameMode].score > 0 && gModeSaves[gameMode].ai0 > 0 && gModeSaves[gameMode].ai1 > 0 && gModeSaves[gameMode].ai2 > 0 && (gModeSaves[gameMode].wins > 0 || gModeSaves[gameMode].losses > 0 || gModeSaves[gameMode].score != startChips)) {
                playerScore = gModeSaves[gameMode].score;
                ais.at(0).score = gModeSaves[gameMode].ai0;
                ais.at(1).score = gModeSaves[gameMode].ai1;
                ais.at(2).score = gModeSaves[gameMode].ai2;
                roundNum = gModeSaves[gameMode].round + 1;
                streakCount = gModeSaves[gameMode].streak;
                totalWins = gModeSaves[gameMode].wins;
                totalLosses = gModeSaves[gameMode].losses;
            } else {
                playerScore = startChips; roundNum = 1; streakCount = 0;
                totalWins = 0; totalLosses = 0;
                for (int i = 0; i < 3; ++i) ais.at(i).score = startChips;
                if (gameMode >= 0 && gameMode < 12) {
                    gModeSaves[gameMode] = {startChips, startChips, startChips, startChips, 1, 0, 0, 0, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
                    saveModeRecords();
                }
            }
            matchOverByBankrupt = false;
        } else {
            roundNum++;
        }
        roundStartScores = {ais.at(0).score, ais.at(1).score, ais.at(2).score, playerScore};
        int wType = (gameMode == 2 || gameMode == 4) ? 1 : (gameMode == 6 ? 2 : (gameMode == 7 ? 3 : 0));
        wall = buildWall(wType);
        if (gameMode == 1) {
            doraIndicator = wall.back(); wall.pop_back();
            actualDora = getNextDoraTile(doraIndicator);
        }
        if (gameMode == 8) {
            Tile hunInd = wall.back(); wall.pop_back();
            tjHunTile = getNextDoraTile(hunInd);
        }
        if (gameMode == 9) {
            Tile jingInd = wall.back(); wall.pop_back();
            ncUpJing = getNextDoraTile(jingInd);
            ncDnJing = getNextDoraTile(ncUpJing);
        }
        playerHand.clear(); playerMelds.clear(); xuezhanLogs.clear();
        for (int s = 0; s < 4; ++s) { seatDiscards[s].clear(); seatFlowers[s].clear(); seatKnocked[s] = false; }
        lastDiscardSeat = -1;
        gParticles.clear(); winLogScroll = 0; hasWinPanel = false; justDidGang = false; pendingPlayerDraw = false; aiSkipDrawNextTurn = false; justChiOrPeng = false; hideSelfActionBtn = false; showWallReview = false; hideWinPanelForReview = false;
        playerRiichiDeclared = false; playerIppatsu = false; playerXueliuAuto = false; aiXueliuAuto[0] = aiXueliuAuto[1] = aiXueliuAuto[2] = false; singleWaitAuto = false;
        voidSuit = {-1, -1, -1, -1};
        hasWonSeat = {false, false, false, false};

        for (int i = 0; i < 3; ++i) {
            ais.at(i).hand.clear();
            ais.at(i).melds.clear();
        }
        for (int r = 0; r < initTiles; ++r) {
            drawWithFlowerReplace(playerHand, 3);
            for (int i = 0; i < 3; ++i) drawWithFlowerReplace(ais.at(i).hand, i);
        }
        std::sort(playerHand.begin(), playerHand.end());
        cursor = std::max(0, (int)playerHand.size() - 1); turn = 3;

        if (gameMode == 2 || gameMode == 4) {
            for (int i = 0; i < 3; ++i) {
                std::vector<int> sc = {0, 0, 0};
                for (const auto& t : ais.at(i).hand) if (t.suit < 3) sc.at(t.suit)++;
                int minS = 0;
                if (sc.at(1) < sc.at(minS)) minS = 1;
                if (sc.at(2) < sc.at(minS)) minS = 2;
                voidSuit.at(i) = minS;
                ais.at(i).bubble = "本局我定缺【" + suitNameCN(minS) + "】！";
            }
            std::vector<int> pSc = {0, 0, 0};
            for (const auto& t : playerHand) if (t.suit < 3) pSc.at(t.suit)++;
            dingQueCursor = 0;
            if (pSc.at(1) < pSc.at(dingQueCursor)) dingQueCursor = 1;
            if (pSc.at(2) < pSc.at(dingQueCursor)) dingQueCursor = 2;
            phase = 5;
            diceAnimStart = SDL_GetTicks();
            statusMsg = "正在掷骰子定庄开门...";
        } else {
            phase = 5;
            diceAnimStart = SDL_GetTicks();
            statusMsg = "正在掷骰子定庄开门...";
        }
   };
    std::function<bool(const Tile&, int)> checkPlayerReactions;
    auto tryAIHuOnly = [&](const Tile& t, int fromSeat) -> bool {
        bool allow7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
        for (int step = 1; step <= 3; ++step) {
            int seat = (fromSeat + step) % 4;
            if (seat == 3 || seat == fromSeat || hasWonSeat.at(seat)) continue;
            if ((gameMode == 2 || gameMode == 4) && hasVoidTiles(ais.at(seat).hand, voidSuit.at(seat))) continue;
            auto aiTest = ais.at(seat).hand;
            aiTest.push_back(t);
            if ((gameMode != 7 || seatKnocked[seat]) && canSeatWin(aiTest, allow7)) {
                if (gameMode != 1 || checkHasValidRiichiYaku(aiTest, ais.at(seat).melds, false, false)) {
                    std::sort(ais.at(seat).hand.begin(), ais.at(seat).hand.end());
                    ais.at(seat).hand.push_back(t);
                    lastDiscard = t;
                    lastDiscardFrom = fromSeat;
                    ais.at(seat).bubble = "【点炮胡！】" + ais.at(seat).huLine;
                    playAiActionVoice(ais.at(seat), ais.at(seat).huVoice, "hu", gSfxHu, true);
                    handleSeatWin(evaluateWinFull(seat, ais.at(seat).name, aiTest, ais.at(seat).melds, gameMode, false, false,
                                                  false, false, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), fromSeat, ((gameMode == 7) ? (int)seatFlowers[seat].size() : 0), wall), false, fromSeat);
                    return true;
                }
            }
        }
        return false;
    };

    auto tryAIReactions = [&](const Tile& t, int fromSeat) -> bool {
        bool allow7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
        for (int step = 1; step <= 3; ++step) {
            int seat = (fromSeat + step) % 4;
            if (seat == 3 || seat == fromSeat || hasWonSeat.at(seat)) continue;
            if ((gameMode == 2 || gameMode == 4) && hasVoidTiles(ais.at(seat).hand, voidSuit.at(seat))) continue;
            auto aiTest = ais.at(seat).hand;
            aiTest.push_back(t);
            if ((gameMode != 7 || seatKnocked[seat]) && canSeatWin(aiTest, allow7)) {
                if (gameMode != 1 || checkHasValidRiichiYaku(aiTest, ais.at(seat).melds, false, false)) {
                    std::sort(ais.at(seat).hand.begin(), ais.at(seat).hand.end());
                    ais.at(seat).hand.push_back(t);
                    lastDiscard = t;
                    lastDiscardFrom = fromSeat;
                    ais.at(seat).bubble = "【点炮胡！】" + ais.at(seat).huLine;
                    playAiActionVoice(ais.at(seat), ais.at(seat).huVoice, "hu", gSfxHu, true);
                    handleSeatWin(evaluateWinFull(seat, ais.at(seat).name, aiTest, ais.at(seat).melds, gameMode, false, false,
                                                  false, false, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), fromSeat, ((gameMode == 7) ? (int)seatFlowers[seat].size() : 0), wall), false, fromSeat);
                    return true;
                }
            }
        }
        for (int step = 1; step <= 3; ++step) {
            int seat = (fromSeat + step) % 4;
            if (seat == 3 || seat == fromSeat || hasWonSeat.at(seat)) continue;
            if (gameMode == 7 && seatKnocked[seat]) continue;
            if (gameMode == 4 && aiXueliuAuto[seat]) continue;
            if ((gameMode == 2 || gameMode == 4) && t.suit == voidSuit.at(seat)) continue;
            AIPlayer& ai = ais.at(seat);
            int same = countTile(ai.hand, t);
            if (same >= 3 && !wall.empty()) {
                if (fromSeat >= 0 && fromSeat < 4 && !seatDiscards[fromSeat].empty()) {
                    seatDiscards[fromSeat].pop_back();
                    lastDiscardSeat = -1;
                }
                for (int k = 0; k < 3; ++k) removeOneTile(ai.hand, t.suit, t.val);
                ai.melds.push_back({2, {t, t, t, t}});
                ai.bubble = ai.gangLine;
                playAiActionVoice(ai, ai.gangVoice, "gang", gSfxGang ? gSfxGang : gSfxPlay, true);
                playerIppatsu = false; applySichuanGangMoney(seat, false);
                drawWithFlowerReplace(ai.hand, seat);
                if (!hasVoidTiles(ai.hand, voidSuit.at(seat)) && (gameMode != 7 || seatKnocked[seat]) && canWinShape(ai.hand, allow7, true)) {
                    ai.bubble = ai.huLine;
                    playAiActionVoice(ai, ai.huVoice, "hu", gSfxHu, true);
                    handleSeatWin(evaluateWinFull(seat, ai.name, ai.hand, ai.melds, gameMode, true, true,
                                                  false, false, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), -1, ((gameMode == 7) ? (int)seatFlowers[seat].size() : 0), wall), true, -1);
                    return true;
                }
                turn = seat; phase = 1; aiSkipDrawNextTurn = true;
                aiTimer = SDL_GetTicks();
                statusMsg = ai.name + " 明杠补牌，准备出牌...";
                return true;
            }
            if (same >= 2 && ai.hand.size() >= 4) {
                if (fromSeat >= 0 && fromSeat < 4 && !seatDiscards[fromSeat].empty()) {
                    seatDiscards[fromSeat].pop_back();
                    lastDiscardSeat = -1;
                }
                removeOneTile(ai.hand, t.suit, t.val);
                removeOneTile(ai.hand, t.suit, t.val);
                playerIppatsu = false; ai.melds.push_back({1, {t, t, t}});
                ai.bubble = ai.pengLine;
                playAiActionVoice(ai, ai.pengVoice, "peng", gSfxPeng ? gSfxPeng : gSfxPlay, true);
                turn = seat; phase = 1; aiSkipDrawNextTurn = true;
                aiTimer = SDL_GetTicks();
                statusMsg = ai.name + " 碰了【" + t.label + "】，准备出牌...";
                return true;
            }
        }
        int nextSeat = (fromSeat + 1) % 4;
        if (gameMode != 2 && gameMode != 3 && gameMode != 4 && gameMode != 6 && !(gameMode == 7 && seatKnocked[nextSeat]) && nextSeat != 3 && !hasWonSeat.at(nextSeat) && t.suit < 3 && ais.at(nextSeat).hand.size() >= 4) {
            AIPlayer& ai = ais.at(nextSeat);
            int v = t.val;
            int p1 = -1, p2 = -1;
            if (hasTileVal(ai.hand, t.suit, v - 2) && hasTileVal(ai.hand, t.suit, v - 1)) { p1 = v - 2; p2 = v - 1; }
            else if (hasTileVal(ai.hand, t.suit, v - 1) && hasTileVal(ai.hand, t.suit, v + 1)) { p1 = v - 1; p2 = v + 1; }
            else if (hasTileVal(ai.hand, t.suit, v + 1) && hasTileVal(ai.hand, t.suit, v + 2)) { p1 = v + 1; p2 = v + 2; }

            if (p1 != -1 && (std::rand() % 100) < 65) {
                if (fromSeat >= 0 && fromSeat < 4 && !seatDiscards[fromSeat].empty()) {
                    seatDiscards[fromSeat].pop_back();
                    lastDiscardSeat = -1;
                }
                removeOneTile(ai.hand, t.suit, p1);
                removeOneTile(ai.hand, t.suit, p2);
                std::vector<Tile> mt = {
                    {t.suit, p1, makeTileLabel(t.suit, p1)},
                    t,
                    {t.suit, p2, makeTileLabel(t.suit, p2)}
                };
                std::sort(mt.begin(), mt.end());
                playerIppatsu = false; ai.melds.push_back({0, mt});
                ai.bubble = ai.chiLine;
                playAiActionVoice(ai, ai.chiVoice, "chi", gSfxChi ? gSfxChi : gSfxPlay, true);
                turn = nextSeat; phase = 1; aiSkipDrawNextTurn = true;
                aiTimer = SDL_GetTicks();
                statusMsg = ai.name + " 吃了【" + t.label + "】，准备出牌...";
                return true;
            }
        }
        return false;
    };

    checkPlayerReactions = [&](const Tile& t, int fromSeat) -> bool {
        if (hasWonSeat.at(3)) return false;
        optHu = false; optGang = false; optPeng = false; optChis.clear();
        bool allow7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
        bool noVoidLeft = !hasVoidTiles(playerHand, voidSuit.at(3));
        auto testWin = playerHand;
        testWin.push_back(t);
                if (noVoidLeft && (gameMode != 7 || seatKnocked[3]) && canSeatWin(testWin, allow7)) {
            if (gameMode != 1 || checkHasValidRiichiYaku(testWin, playerMelds, false, playerRiichiDeclared)) {
                if (gameMode == 4 && playerXueliuAuto) {
                    lastDiscard = t;
                    lastDiscardFrom = fromSeat;
                    playerHand.push_back(t);
                    std::string feederName = (fromSeat >= 0 && fromSeat < 3) ? ais.at(fromSeat).name : "对家";
                    if (fromSeat >= 0 && fromSeat < 3) {
                        ais.at(fromSeat).bubble = ais.at(fromSeat).loseLine;
                        playAiActionVoice(ais.at(fromSeat), ais.at(fromSeat).loseVoice, "lose", gSfxHu, true);
                    } else {
                        playPlayerActionVoice(3, gSfxHu);
                    }
                    WinResult xlRes = evaluateWinFull(3, "你", playerHand, playerMelds, gameMode, false, false,
                                                      false, false, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), fromSeat, streakCount, wall);
                    xlRes.title = "(血流接炮) 你胡了 " + feederName + " 打出的【" + t.label + "】！";
                    handleSeatWin(xlRes, false, fromSeat);
                    return true;
                }
                optHu = true;
            }
        }
        if (gameMode == 4 && playerXueliuAuto) return false; // 血流已胡牌后不再提示吃碰杠
        if (!playerRiichiDeclared && !(gameMode == 7 && seatKnocked[3]) && !((gameMode == 2 || gameMode == 4) && t.suit == voidSuit.at(3))) {
            int same = countTile(playerHand, t);
            if (same >= 3) optGang = true;
            if (same >= 2) optPeng = true;
            if (gameMode != 2 && gameMode != 3 && gameMode != 4 && gameMode != 6 && fromSeat == 2 && t.suit < 3) {
                int v = t.val;
                if (hasTileVal(playerHand, t.suit, v - 2) && hasTileVal(playerHand, t.suit, v - 1)) optChis.push_back({v - 2, v - 1});
                if (hasTileVal(playerHand, t.suit, v - 1) && hasTileVal(playerHand, t.suit, v + 1)) optChis.push_back({v - 1, v + 1});
                if (hasTileVal(playerHand, t.suit, v + 1) && hasTileVal(playerHand, t.suit, v + 2)) optChis.push_back({v + 1, v + 2});
            }
        }
        if (optHu || optGang || optPeng || !optChis.empty()) {
            lastDiscard = t;
            lastDiscardFrom = fromSeat;
            phase = 2;
            reactBtnCursor = 0;
            statusMsg = "可抢牌！";
            if (optHu) statusMsg += " (Y)胡牌";
            if (optGang) statusMsg += " (L)明杠";
            if (optPeng) statusMsg += " (X)碰牌";
            if (!optChis.empty()) statusMsg += " (A)吃牌";
            statusMsg += " | (B)跳过";
            return true;
        }
        return false;
    };
    logStep("9: entering main loop");
    bool loggedFirstFrame = false;

#ifndef __SWITCH__
    enum {
        HidNpadButton_A = 1 << 0, HidNpadButton_B = 1 << 1, HidNpadButton_X = 1 << 2, HidNpadButton_Y = 1 << 3,
        HidNpadButton_L = 1 << 4, HidNpadButton_R = 1 << 5, HidNpadButton_ZL = 1 << 6, HidNpadButton_ZR = 1 << 7,
        HidNpadButton_Plus = 1 << 8, HidNpadButton_Minus = 1 << 9
    };
    bool appRunning = true;
    auto isLoopActive = [&]() -> bool { return appRunning; };
#else
    auto isLoopActive = [&]() -> bool { return appletMainLoop(); };
#endif

    while (isLoopActive()) {
        if (!loggedFirstFrame) { logStep("10: loop running"); loggedFirstFrame = true; }
        uint64_t kDown = 0, kHeld = 0;
        bool btnUp = false, btnDown = false, btnLeft = false, btnRight = false;
        bool rStickUp = false, rStickDown = false;
        bool touchTapped = false;
        int touchX = -1, touchY = -1;

#ifdef __SWITCH__
        padUpdate(&pad);
        kDown = padGetButtonsDown(&pad);
        kHeld = padGetButtons(&pad);
        static Uint32 sDirRepeatTick = 0;
        uint64_t dirMask = HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right |
                           HidNpadButton_StickLUp | HidNpadButton_StickLDown | HidNpadButton_StickLLeft | HidNpadButton_StickLRight;
        uint64_t dirFire = (kDown & dirMask);
        if (dirFire) {
            sDirRepeatTick = SDL_GetTicks() + 260;
        } else if ((kHeld & dirMask) && SDL_GetTicks() >= sDirRepeatTick) {
            dirFire = (kHeld & dirMask);
            sDirRepeatTick = SDL_GetTicks() + 110;
        }
        btnUp    = (dirFire & (HidNpadButton_Up    | HidNpadButton_StickLUp)) != 0;
        btnDown  = (dirFire & (HidNpadButton_Down  | HidNpadButton_StickLDown)) != 0;
        rStickUp   = (kHeld & HidNpadButton_StickRUp) != 0;
        rStickDown = (kHeld & HidNpadButton_StickRDown) != 0;
        btnLeft  = (dirFire & (HidNpadButton_Left  | HidNpadButton_StickLLeft)) != 0;
        btnRight = (dirFire & (HidNpadButton_Right | HidNpadButton_StickLRight)) != 0;

        HidTouchScreenState touchState = {0};
        hidGetTouchScreenStates(&touchState, 1);
        if (touchState.count > 0 && prevTouch.count == 0) {
            touchTapped = true;
            touchX = (int)touchState.touches[0].x;
            touchY = (int)touchState.touches[0].y;
        }
        prevTouch = touchState;
#else
        static int padAxisX = 0, padAxisY = 0, padRAxisY = 0;
        static Uint32 padStickRepeatTick = 0;
        static bool padTrigL = false, padTrigR = false;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
#ifndef __ANDROID__
                appRunning = false;
#endif
            } else if (ev.type == SDL_RENDER_TARGETS_RESET || ev.type == SDL_RENDER_DEVICE_RESET) {
                for (auto& kv : gTextCache) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
                gTextCache.clear();
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                if (SDL_IsGameController(ev.cdevice.which)) SDL_GameControllerOpen(ev.cdevice.which);
            } else if (ev.type == SDL_JOYDEVICEADDED) {
                const char* jName = SDL_JoystickNameForIndex(ev.jdevice.which);
                std::string jStr = jName ? jName : "";
                if (jStr.find("Accelerometer") == std::string::npos && jStr.find("Sensor") == std::string::npos && jStr.find("Gyro") == std::string::npos) {
                    if (!SDL_IsGameController(ev.jdevice.which)) SDL_JoystickOpen(ev.jdevice.which);
                }
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                switch (ev.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_DPAD_UP:    btnUp = true; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  btnDown = true; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  btnLeft = true; break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: btnRight = true; break;
                    case SDL_CONTROLLER_BUTTON_A:             kDown |= HidNpadButton_A; break;
                    case SDL_CONTROLLER_BUTTON_B:             kDown |= HidNpadButton_B; break;
                    case SDL_CONTROLLER_BUTTON_X:             kDown |= HidNpadButton_X; break;
                    case SDL_CONTROLLER_BUTTON_Y:             kDown |= HidNpadButton_Y; break;
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  kDown |= HidNpadButton_L; break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: kDown |= HidNpadButton_R; break;
                    case SDL_CONTROLLER_BUTTON_START:         kDown |= HidNpadButton_Plus; break;
                    case SDL_CONTROLLER_BUTTON_BACK:          kDown |= HidNpadButton_Minus; break;
                }
            } else if (ev.type == SDL_CONTROLLERAXISMOTION) {
                if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                    padAxisX = (std::abs((int)ev.caxis.value) > 14000) ? (int)ev.caxis.value : 0;
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                    padAxisY = (std::abs((int)ev.caxis.value) > 14000) ? (int)ev.caxis.value : 0;
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY) {
                    padRAxisY = (std::abs((int)ev.caxis.value) > 12000) ? (int)ev.caxis.value : 0;
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                    bool pressed = (ev.caxis.value > 16000);
                    if (pressed && !padTrigL) kDown |= HidNpadButton_ZL;
                    padTrigL = pressed;
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                    bool pressed = (ev.caxis.value > 16000);
                    if (pressed && !padTrigR) kDown |= HidNpadButton_ZR;
                    padTrigR = pressed;
                }
            } else if (ev.type == SDL_JOYHATMOTION) {
                // 兼容未收录进标准库的老款/杂牌蓝牙手柄十字键
                if (ev.jhat.value & SDL_HAT_UP)    btnUp = true;
                if (ev.jhat.value & SDL_HAT_DOWN)  btnDown = true;
                if (ev.jhat.value & SDL_HAT_LEFT)  btnLeft = true;
                if (ev.jhat.value & SDL_HAT_RIGHT) btnRight = true;
            } else if (ev.type == SDL_JOYAXISMOTION) {
                if (!SDL_IsGameController(ev.jaxis.which)) {
                    if (ev.jaxis.axis == 0) padAxisX = (std::abs((int)ev.jaxis.value) > 14000) ? (int)ev.jaxis.value : 0;
                    else if (ev.jaxis.axis == 1) padAxisY = (std::abs((int)ev.jaxis.value) > 14000) ? (int)ev.jaxis.value : 0;
                }
            } else if (ev.type == SDL_JOYBUTTONDOWN) {
                if (!SDL_IsGameController(ev.jbutton.which)) {
                    switch (ev.jbutton.button) {
                        case 0: kDown |= HidNpadButton_A; break;
                        case 1: kDown |= HidNpadButton_B; break;
                        case 2: kDown |= HidNpadButton_X; break;
                        case 3: kDown |= HidNpadButton_Y; break;
                        case 4: kDown |= HidNpadButton_L; break;
                        case 5: kDown |= HidNpadButton_R; break;
                        case 6: kDown |= HidNpadButton_Minus; break;
                        case 7: kDown |= HidNpadButton_Plus; break;
                    }
                }
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                switch (ev.key.keysym.sym) {
                    case SDLK_UP: case SDLK_w: btnUp = true; break;
                    case SDLK_DOWN: case SDLK_s: btnDown = true; break;
                    case SDLK_LEFT: case SDLK_a: btnLeft = true; break;
                    case SDLK_RIGHT: case SDLK_d: btnRight = true; break;
                    case SDLK_RETURN: case SDLK_RETURN2: case SDLK_KP_ENTER: case SDLK_SELECT:
                    case SDLK_SPACE: case SDLK_z: kDown |= HidNpadButton_A; break;
                    case SDLK_ESCAPE: case SDLK_AC_BACK: case SDLK_x: kDown |= HidNpadButton_B; break;
                    case SDLK_MENU: case SDLK_APPLICATION: case SDLK_F1: kDown |= HidNpadButton_Plus; break;
                    case SDLK_c: kDown |= HidNpadButton_X; break;
                    case SDLK_v: kDown |= HidNpadButton_Y; break;
                    case SDLK_q: kDown |= HidNpadButton_L; break;
                    case SDLK_e: kDown |= HidNpadButton_R; break;
                    case SDLK_TAB: kDown |= HidNpadButton_ZL; break;
                    case SDLK_r: kDown |= HidNpadButton_ZR; break;
                    case SDLK_BACKSPACE: kDown |= HidNpadButton_Minus; break;
                }
            } else if (ev.type == SDL_FINGERDOWN) {
                static Uint32 lastFingerTick = 0;
                Uint32 nowTick = SDL_GetTicks();
                if (nowTick - lastFingerTick >= 100) {
                    lastFingerTick = nowTick;
                    touchTapped = true;
                    touchX = (int)(ev.tfinger.x * 1280.0f);
                    touchY = (int)(ev.tfinger.y * 720.0f);
                }
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (ev.wheel.y > 0) btnUp = true;
                else if (ev.wheel.y < 0) btnDown = true;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                touchTapped = true;
                touchX = ev.button.x;
                touchY = ev.button.y;
            }
        }
        // 处理蓝牙手柄左摇杆方向触发与顺滑连发
        if (padAxisX != 0 || padAxisY != 0) {
            Uint32 nowT = SDL_GetTicks();
            if (nowT >= padStickRepeatTick) {
                if (std::abs(padAxisX) >= std::abs(padAxisY)) {
                    if (padAxisX < 0) btnLeft = true;
                    else btnRight = true;
                } else {
                    if (padAxisY < 0) btnUp = true;
                    else btnDown = true;
                }
                padStickRepeatTick = nowT + (padStickRepeatTick == 0 ? 260 : 130);
            }
        } else {
            padStickRepeatTick = 0;
        }
        if (padRAxisY < -12000) rStickUp = true;
        else if (padRAxisY > 12000) rStickDown = true;
#endif

        if (touchTapped && touchY >= 0 && touchY <= 48) {
            if (inMenu && !showRoster && hasPausedGame && touchX >= 725 && touchX <= 840) { kDown |= HidNpadButton_B; touchTapped = false; }
            else if (inMenu && !showRoster && touchX >= 850 && touchX <= 965) { showRoster = true; rosterCursor = 0; playSfx(gSfxPlay); touchTapped = false; }
            else if (inMenu && !showRoster && touchX >= 980 && touchX <= 1090) { kDown |= HidNpadButton_ZL; touchTapped = false; }
            else if (inMenu && !showRoster && touchX >= 1105 && touchX <= 1215) { kDown |= HidNpadButton_Plus; touchTapped = false; }
            else if (!inMenu && touchX >= 835 && touchX <= 933) {
                gEnableDiscardHint = 1 - gEnableDiscardHint;
                saveVolumeConfig();
                if (gEnableDiscardHint == 1 && phase == 0) updatePlayerDiscardHint();
                else gRecommendedIdx = -1;
                playSfx(gSfxPlay);
                statusMsg = (gEnableDiscardHint == 1) ? "已开启【智能推荐出牌】提示" : "已关闭【智能推荐出牌】提示";
                touchTapped = false;
            }
            else if (!inMenu && touchX >= 945 && touchX <= 1043) { kDown |= HidNpadButton_R; touchTapped = false; }
            else if (!inMenu && touchX >= 1055 && touchX <= 1153) { kDown |= HidNpadButton_Plus; touchTapped = false; }
            else if (!inMenu && touchX >= 1165 && touchX <= 1265) { kDown |= HidNpadButton_Minus; touchTapped = false; }
        }
        if (!inMenu && !showSettings && (kDown & HidNpadButton_R) && phase != 3) {
            static Uint32 sLastTauntTick = 0;
            if (SDL_GetTicks() - sLastTauntTick >= 1500) {
                sLastTauntTick = SDL_GetTicks();
                std::vector<std::string> maleTaunts = {
                    "少侠：各位别急，慢慢斟酌出牌便是。",
                    "少侠：这局手气不错，我也快听牌了。",
                    "少侠：茶已备好，且看下一张如何。",
                    "少侠：承让承让，今晚我可要赢一局啦。"
                };
                std::vector<std::string> femaleTaunts = {
                    "女侠：好牌不怕晚，痛快出牌便是！",
                    "女侠：风向已变，诸位可别轻易点炮！",
                    "女侠：牌局正酣，莫要犹豫，出牌吧！",
                    "女侠：今晚手感极佳，这局我就不客气啦！"
                };
                int tIdx = std::rand() % 4;
                statusMsg = (gPlayerGender == 1) ? femaleTaunts[tIdx] : maleTaunts[tIdx];
                playPlayerActionVoice(6 + tIdx, gSfxTaunt ? gSfxTaunt : gSfxPlay);
                int targetAi = (turn >= 0 && turn < 3) ? turn : (std::rand() % 3);
                int rLine = std::rand() % 3;
                ais.at(targetAi).bubble = ais.at(targetAi).tauntReplyLine;
                playAiActionVoice(ais.at(targetAi), ais.at(targetAi).lineVoices.at(rLine), std::to_string(rLine + 1), gSfxPlay, true, 2);
            }
        }
        if (touchTapped && !inMenu && !playerHand.empty() && playerHand.size() <= 2 &&
            !playerRiichiDeclared && !(gameMode == 4 && playerXueliuAuto) && !(gameMode == 7 && seatKnocked[3]) &&
            touchX >= 505 && touchX <= 775 && touchY >= 416 && touchY <= 452) {
            singleWaitAuto = !singleWaitAuto;
            playSfx(gSfxPlay);
            statusMsg = singleWaitAuto ? "已开启【单吊挂机】(摸牌停留1.8秒，随时可点取消换牌)" : "已取消单吊挂机，恢复手动出牌";
            touchTapped = false;
        }
        if (touchTapped && !inMenu && phase == 0 && (gameMode == 1 || gameMode == 7) && touchX >= 520 && touchX <= 760 && touchY >= 485 && touchY <= 529) {
            kDown |= HidNpadButton_ZR;
            touchTapped = false;
        }

        if (!gBgmList.empty() && (!Mix_PlayingMusic() || (kDown & HidNpadButton_ZL))) playRandomBgm();

        if (kDown & HidNpadButton_Plus) {
            if (showSettings) saveVolumeConfig();
            showSettings = !showSettings;
            confirmExitMode = false;
            if (showSettings) settingsCursor = 0;
        }

        if (showSettings) {
            // settingsCursor: 0=BGM, 1=语音, 2=音效, 3=主题皮肤, 4=我的形象, 5=出牌节奏, 6=保存并返回, 7=退出游戏
            bool triggerExitNow = false;
            if (btnUp) {
                if (settingsCursor == 7 || settingsCursor == 8) settingsCursor = 6;
                else if (settingsCursor > 0) settingsCursor--;
                else settingsCursor = 7;
                confirmExitMode = false;
                playSfx(gSfxPlay);
            }
            if (btnDown) {
                if (settingsCursor < 6) settingsCursor++;
                else if (settingsCursor == 6) settingsCursor = 7;
                else settingsCursor = 0;
                confirmExitMode = false;
                playSfx(gSfxPlay);
            }

            if (touchTapped) {
                if (touchX >= 665 && touchX <= 1005 && touchY >= 543 && touchY <= 595) {
                    settingsCursor = 7;
                    kDown |= HidNpadButton_B;
                } else if (touchX < 190 || touchX > 1090 || touchY < 105 || touchY > 615) {
                    kDown |= HidNpadButton_B;
                } else if (touchX >= 275 && touchX <= 615 && touchY >= 543 && touchY <= 595) {
                    settingsCursor = 8;
                    if (confirmExitMode) triggerExitNow = true;
                    else { confirmExitMode = true; playSfx(gSfxPlay); }
                } else if (touchX >= 220 && touchX <= 690) {
                    for (int i = 0; i < 7; ++i) {
                        int ry = 207 + i * 47;
                        if (touchY >= ry && touchY <= ry + 42) {
                            settingsCursor = i;
                            confirmExitMode = false;
                            if (i < 3) {
                                if (touchX < 525) btnLeft = true;
                                else btnRight = true;
                            } else {
                                btnRight = true;
                            }
                            break;
                        }
                    }
                }
            }

            if (settingsCursor == 7 || settingsCursor == 8) {
                if (btnLeft || btnRight) {
                    settingsCursor = (settingsCursor == 7) ? 8 : 7;
                    confirmExitMode = false;
                    playSfx(gSfxPlay);
                }
                if (kDown & HidNpadButton_A) {
                    if (settingsCursor == 7) kDown |= HidNpadButton_B;
                    else {
                        if (confirmExitMode) triggerExitNow = true;
                        else { confirmExitMode = true; playSfx(gSfxPlay); }
                    }
                }
            } else if (settingsCursor == 3) {
                if (btnLeft || btnRight || (kDown & HidNpadButton_A)) {
                    gThemeMode = 1 - gThemeMode; saveVolumeConfig(); playSfx(gSfxPlay);
                }
            } else if (settingsCursor == 4) {
                if (btnLeft || btnRight || (kDown & HidNpadButton_A)) {
                    gPlayerGender = 1 - gPlayerGender; saveVolumeConfig(); playSfx(gSfxPlay);
                }
            } else if (settingsCursor == 5) {
                if (btnLeft) {
                    gPlaySpeedMode = (gPlaySpeedMode + 2) % 3; saveVolumeConfig(); playSfx(gSfxPlay);
                } else if (btnRight || (kDown & HidNpadButton_A)) {
                    gPlaySpeedMode = (gPlaySpeedMode + 1) % 3; saveVolumeConfig(); playSfx(gSfxPlay);
                }
            } else if (settingsCursor == 6) {
                if (btnLeft || btnRight || (kDown & HidNpadButton_A)) {
                    gEnableDiscardHint = 1 - gEnableDiscardHint; saveVolumeConfig(); playSfx(gSfxPlay);
                }
            } else {
                int delta = 0;
                if (btnLeft) delta = -8;
                if (btnRight) {
                    int curV = (settingsCursor == 0) ? gVolBgm : (settingsCursor == 1 ? gVolVoice : gVolSfx);
                    if (curV >= 100) { settingsCursor = 7; playSfx(gSfxPlay); }
                    else delta = 8;
                }
                if (delta != 0) {
                    if (settingsCursor == 0) gVolBgm = std::max(0, std::min(100, gVolBgm + delta));
                    else if (settingsCursor == 1) gVolVoice = std::max(0, std::min(100, gVolVoice + delta));
                    else gVolSfx = std::max(0, std::min(100, gVolSfx + delta));
                    applyBgmVolume(); saveVolumeConfig();
                    if (settingsCursor == 2) playSfx(gSfxPlay);
                    else if (settingsCursor == 1 && gSfxHu) Mix_PlayChannel(1, gSfxHu, 0);
                }
            }

            if (triggerExitNow) {
                saveVolumeConfig();
                playSfx(gSfxPlay);
#ifndef __SWITCH__
                appRunning = false;
#endif
                break;
            }

            if (kDown & HidNpadButton_B) {
                showSettings = false;
                confirmExitMode = false;
                saveVolumeConfig();
                playSfx(gSfxPlay);
            }
            drawSettingsOverlay();
            SDL_RenderPresent(ren);
            continue;
        }
        if (inMenu) {
            if (showRoster) {
                auto togglePickChar = [&](int cid) {
                    auto it = std::find(customSeatIds.begin(), customSeatIds.end(), cid);
                    if (it != customSeatIds.end()) customSeatIds.erase(it);
                    else {
                        if ((int)customSeatIds.size() >= 3) customSeatIds.erase(customSeatIds.begin());
                        customSeatIds.push_back(cid);
                    }
                    playSfx(gSfxPlay);
                };
                if (btnLeft)  { rosterCursor = (rosterCursor % 3 == 0) ? (rosterCursor + 2) : (rosterCursor - 1); playSfx(gSfxPlay); }
                if (btnRight) { rosterCursor = (rosterCursor % 3 == 2) ? (rosterCursor - 2) : (rosterCursor + 1); playSfx(gSfxPlay); }
                if (btnUp || btnDown) { rosterCursor = (rosterCursor + 3) % 6; playSfx(gSfxPlay); }
                if (kDown & HidNpadButton_A) togglePickChar(rosterCursor);
                if (kDown & HidNpadButton_X) { customSeatIds.clear(); playSfx(gSfxPlay); }
                if (kDown & HidNpadButton_B) { showRoster = false; playSfx(gSfxPlay); }
                if (touchTapped) {
                    for (int i = 0; i < 6; ++i) {
                        int col = i % 3, row = i / 3;
                        SDL_Rect card = {145 + col * 335, 165 + row * 195, 315, 178};
                        if (touchX >= card.x && touchX <= card.x + card.w && touchY >= card.y && touchY <= card.y + card.h) {
                            rosterCursor = i; togglePickChar(i); break;
                        }
                    }
                    if (touchX >= 340 && touchX <= 610 && touchY >= 575 && touchY <= 628) { customSeatIds.clear(); playSfx(gSfxPlay); }
                    else if (touchX >= 670 && touchX <= 940 && touchY >= 575 && touchY <= 628) { showRoster = false; playSfx(gSfxPlay); }
                }
                SDL_SetRenderDrawColor(ren, 10, 36, 22, 255); SDL_RenderClear(ren);
                SDL_Rect box = {110, 65, 1060, 590};
                SDL_SetRenderDrawColor(ren, 16, 52, 34, 255); SDL_RenderFillRect(ren, &box);
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &box);
                SDL_Color cGold = {251, 191, 36, 255}, cWhite = {255, 255, 255, 255}, cCyan = {103, 232, 249, 255}, cDark = {20, 20, 20, 255};
                drawText(ren, fontTitle, "六大性格牌友名册 & 自主点将台", 415, 82, cGold);
                std::string rosterTip = ((int)customSeatIds.size() == 3)
                    ? ("已锁定自选阵容（下家/对家/上家）：" + allCharacterPool[customSeatIds[0]].name + "、" + allCharacterPool[customSeatIds[1]].name + "、" + allCharacterPool[customSeatIds[2]].name)
                    : ("当前为【每场随机抽3人】模式（点击卡片满3人即锁定，已选 " + std::to_string(customSeatIds.size()) + "/3 人）");
                drawText(ren, fontSmall, rosterTip, 185, 128, ((int)customSeatIds.size() == 3) ? cGold : cCyan);
                for (int i = 0; i < 6; ++i) {
                    int col = i % 3, row = i / 3;
                    SDL_Rect card = {145 + col * 335, 165 + row * 195, 315, 178};
                    bool isFocus = (rosterCursor == i);
                    auto pickedIt = std::find(customSeatIds.begin(), customSeatIds.end(), i);
                    bool isPicked = (pickedIt != customSeatIds.end());
                    SDL_SetRenderDrawColor(ren, isPicked ? 115 : 22, isPicked ? 28 : 74, isPicked ? 32 : 46, 255); SDL_RenderFillRect(ren, &card);
                    SDL_SetRenderDrawColor(ren, isFocus ? 254 : (isPicked ? 251 : 52), isFocus ? 240 : (isPicked ? 191 : 145), isFocus ? 138 : (isPicked ? 36 : 92), 255); SDL_RenderDrawRect(ren, &card);
                    SDL_Rect av = {card.x + 12, card.y + 16, 86, 86};
                    if (aiNormal.at(i)) SDL_RenderCopy(ren, aiNormal.at(i), nullptr, &av);
                    else { SDL_SetRenderDrawColor(ren, 12, 42, 26, 255); SDL_RenderFillRect(ren, &av); drawText(ren, fontSmall, "立绘待放入", av.x + 6, av.y + 32, cCyan); }
                    drawText(ren, fontBig, allCharacterPool[i].name, card.x + 110, card.y + 14, cGold);
                    drawTextWrapped(ren, fontSmall, "「" + allCharacterPool[i].bubble + "」", card.x + 110, card.y + 48, 195, cWhite);
                    std::string badgeTxt = "点击点将出战";
                    if (isPicked) {
                        int so = (int)std::distance(customSeatIds.begin(), pickedIt);
                        badgeTxt = (so == 0) ? "★已选：坐下家" : ((so == 1) ? "★已选：坐对家" : "★已选：坐上家");
                    }
                    SDL_Rect bdg = {card.x + 12, card.y + 122, 290, 42};
                    SDL_SetRenderDrawColor(ren, isPicked ? 234 : 30, isPicked ? 179 : 58, isPicked ? 8 : 138, 255); SDL_RenderFillRect(ren, &bdg);
                    drawText(ren, fontSmall, badgeTxt, bdg.x + 82, bdg.y + 11, isPicked ? cDark : cWhite);
                }
                SDL_Rect btnRand = {340, 575, 270, 52}, btnDone = {670, 575, 270, 52};
                SDL_SetRenderDrawColor(ren, 30, 64, 175, 255); SDL_RenderFillRect(ren, &btnRand);
                drawText(ren, fontBig, "恢复全随机阵容 (X)", btnRand.x + 36, btnRand.y + 13, cWhite);
                SDL_SetRenderDrawColor(ren, 21, 128, 61, 255); SDL_RenderFillRect(ren, &btnDone);
                drawText(ren, fontBig, "确认并返回大厅 (B)", btnDone.x + 36, btnDone.y + 13, cWhite);
                SDL_RenderPresent(ren);
                continue;
            }
            int totalModes = 10;
            if (menuTopFocus >= 0) {
                int minTop = hasPausedGame ? 0 : 1;
                if (btnLeft) { menuTopFocus = (menuTopFocus > minTop) ? (menuTopFocus - 1) : 3; playSfx(gSfxPlay); }
                if (btnRight) { menuTopFocus = (menuTopFocus < 3) ? (menuTopFocus + 1) : minTop; playSfx(gSfxPlay); }
                if (btnDown) { menuTopFocus = -1; playSfx(gSfxPlay); }
                if (kDown & HidNpadButton_A) {
                    if (menuTopFocus == 0 && hasPausedGame) { inMenu = false; menuTopFocus = -1; playSfx(gSfxPlay); continue; }
                    else if (menuTopFocus == 1) { showRoster = true; rosterCursor = 0; playSfx(gSfxPlay); }
                    else if (menuTopFocus == 2) { playRandomBgm(); playSfx(gSfxPlay); }
                    else if (menuTopFocus == 3) { showSettings = true; settingsCursor = 0; confirmExitMode = false; playSfx(gSfxPlay); }
                }
                if (kDown & HidNpadButton_B) {
                    menuTopFocus = -1;
                    playSfx(gSfxPlay);
                }
            } else {
                if (btnLeft) {
                    if (menuCursor % 2 == 1) menuCursor--;
                    else if (menuCursor + 1 < totalModes) menuCursor++;
                    detailScroll = 0;
                    playSfx(gSfxPlay);
                }
                if (btnRight) {
                    if (menuCursor % 2 == 0 && menuCursor + 1 < totalModes) menuCursor++;
                    else if (menuCursor % 2 == 1) menuCursor--;
                    detailScroll = 0;
                    playSfx(gSfxPlay);
                }
                if (btnUp) {
                    if (menuCursor < 2) {
                        menuTopFocus = 3; // 最上排卡片按【上】直达右上角【游戏设置】
                        playSfx(gSfxPlay);
                    } else {
                        menuCursor -= 2;
                        detailScroll = 0;
                        playSfx(gSfxPlay);
                    }
                }
                if (btnDown) {
                    menuCursor = (menuCursor + 2 < totalModes) ? (menuCursor + 2) : (menuCursor % 2);
                    detailScroll = 0;
                    playSfx(gSfxPlay);
                }
                if (kDown & HidNpadButton_B) {
                    if (hasPausedGame) {
                        inMenu = false;
                        playSfx(gSfxPlay);
                        continue;
                    } else {
                        // 大厅按遥控器返回键：弹出设置并自动聚焦【退出游戏】
                        showSettings = true;
                        settingsCursor = 4;
                        confirmExitMode = true;
                        playSfx(gSfxPlay);
                    }
                }
                if (kDown & HidNpadButton_X) {
                    gModeSaves[menuCursor] = {30000, 30000, 30000, 30000, 1, 0, 0, 0, -1, -1, -1};
                    saveModeRecords();
                    playSfx(gSfxPlay);
                }
                if (kDown & HidNpadButton_A) {
                    gameMode = menuCursor;
                    inMenu = false;
                    gameTopFocus = -1;
                    playSfx(gSfxPlay);
                    startNewGame(true);
                }
            }

            if (touchTapped) {
                menuTopFocus = -1;
                for (int i = 0; i < totalModes; ++i) {
                    int col = i % 2, row = i / 2;
                    SDL_Rect bRect = {38 + col * 305, 148 + row * 68, 292, 58};
                    if (touchX >= bRect.x && touchX <= bRect.x + bRect.w && touchY >= bRect.y && touchY <= bRect.y + bRect.h) {
                        if (menuCursor == i) {
                            gameMode = menuCursor; inMenu = false; gameTopFocus = -1; playSfx(gSfxPlay); startNewGame(true);
                        } else { menuCursor = i; detailScroll = 0; playSfx(gSfxPlay); }
                        break;
                    }
                }
                if (touchX >= 1123 && touchX <= 1217 && touchY >= 546 && touchY <= 582) {
                    gModeSaves[menuCursor] = {30000, 30000, 30000, 30000, 1, 0, 0, 0, -1, -1, -1};
                    saveModeRecords();
                    playSfx(gSfxPlay);
                } else if (touchX >= 740 && touchX <= 1165 && touchY >= 592 && touchY <= 658) {
                    gameMode = menuCursor; inMenu = false; gameTopFocus = -1; playSfx(gSfxPlay); startNewGame(true);
                }
            }

            SDL_SetRenderDrawColor(ren, 12, 46, 28, 255);
            SDL_RenderClear(ren);
            SDL_Rect bgInner = {18, 14, 1244, 692};
            SDL_SetRenderDrawColor(ren, 16, 62, 38, 255);
            SDL_RenderFillRect(ren, &bgInner);
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderDrawRect(ren, &bgInner);

            SDL_Color cGold = {251, 191, 36, 255}, cWhite = {255, 255, 255, 255};
            SDL_Color cDark = {20, 20, 20, 255}, cCyan = {103, 232, 249, 255};

            if (aiNormal.at(2)) { SDL_Rect rL = {38, 52, 76, 76}; SDL_RenderCopy(ren, aiNormal.at(2), nullptr, &rL); }
            if (aiNormal.at(1)) { SDL_Rect rL2 = {126, 52, 76, 76}; SDL_RenderCopy(ren, aiNormal.at(1), nullptr, &rL2); }
            if (aiNormal.at(0)) { SDL_Rect rR = {1166, 52, 76, 76}; SDL_RenderCopy(ren, aiNormal.at(0), nullptr, &rR); }

            SDL_Rect headerBox = {220, 50, 925, 82};
            SDL_SetRenderDrawColor(ren, 115, 22, 26, 255);
            SDL_RenderFillRect(ren, &headerBox);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &headerBox);

            drawText(ren, fontTitle, "今晚别想胡・全能麻将大厅", 475, 56, cGold);
            std::string menuSub = hasPausedGame
                ? "点左侧选玩法预览，点右侧大按钮开局 | 点右上角【继续牌局】秒回"
                : "点左侧按钮查看详细玩法，再次点击或点右侧【立即开始对局】";
            drawText(ren, fontSmall, menuSub, 345, 102, hasPausedGame ? cGold : cCyan);

            auto drawFocusGlow = [&](SDL_Rect r) {
                SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
                SDL_Rect g1 = {r.x - 3, r.y - 3, r.w + 6, r.h + 6};
                SDL_Rect g2 = {r.x - 5, r.y - 5, r.w + 10, r.h + 10};
                SDL_RenderDrawRect(ren, &g1);
                SDL_RenderDrawRect(ren, &g2);
            };
            if (hasPausedGame) {
                SDL_Rect btnResume = {725, 12, 115, 34};
                SDL_SetRenderDrawColor(ren, 21, 128, 61, 255); SDL_RenderFillRect(ren, &btnResume);
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnResume);
                if (menuTopFocus == 0) drawFocusGlow(btnResume);
                drawText(ren, fontSmall, "继续牌局", btnResume.x + 18, btnResume.y + 6, cWhite);
            }
            SDL_Rect btnRoster = {850, 12, 115, 34}, btnBgm = {980, 12, 110, 34}, btnSet = {1105, 12, 110, 34};
            SDL_SetRenderDrawColor(ren, 147, 51, 234, 255); SDL_RenderFillRect(ren, &btnRoster);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnRoster);
            if (menuTopFocus == 1) drawFocusGlow(btnRoster);
            drawText(ren, fontSmall, "牌友名册", btnRoster.x + 18, btnRoster.y + 6, cGold);
            SDL_SetRenderDrawColor(ren, 30, 58, 138, 255); SDL_RenderFillRect(ren, &btnBgm);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnBgm);
            if (menuTopFocus == 2) drawFocusGlow(btnBgm);
            drawText(ren, fontSmall, "切换BGM", btnBgm.x + 18, btnBgm.y + 6, cWhite);
            SDL_SetRenderDrawColor(ren, 120, 53, 15, 255); SDL_RenderFillRect(ren, &btnSet);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnSet);
            if (menuTopFocus == 3) drawFocusGlow(btnSet);
            drawText(ren, fontSmall, "游戏设置", btnSet.x + 16, btnSet.y + 6, cGold);

            struct ModeCard { std::string shortName, title, tag, l1, l2, l3, l4; SDL_Color tagCol; };
            std::vector<ModeCard> cards = {
                {"1. 台湾 16 张", "1. 台湾 16 张麻将", "16张・连庄",
                 "・起手 16 张牌，凑齐 5 组顺刻 + 1 对将眼即可胡牌",
                 "・经典台数制：底台、门清、自摸、三元刻、碰碰胡、一色",
                 "・支持庄家连庄加台，连庄次数越高结算翻倍越爽快",
                 "・初始筹码：30,000 分（任意一家负分即破产结算）", {220, 38, 38, 255}},
                {"2. 日本立直", "2. 日本 13 张立直麻将", "立直・宝牌",
                 "・起手 13 张牌，支持七对子、宝牌指示牌翻倍加成",
                 "・门前清听牌时可点击【宣言立直】投入 1000 点拍棒立直",
                 "・支持一发、断幺九、役牌、满贯、跳满、倍满至累计役满",
                 "・初始点数：30,000 点（负分击飞结束比赛）", {37, 99, 235, 255}},
                {"3. 四川血战", "3. 四川血战到底", "定缺・血战",
                 "・108 张纯万筒条（无字牌），开局必须选定一门定缺花色",
                 "・支持刮风下雨（明暗杠实时收税）、暗七对、清一色、带根加番",
                 "・一家胡牌不散场，直到三家胡牌或摸光牌墙才结束本局！",
                 "・初始筹码：30,000 分（负分破产结算）", {217, 119, 6, 255}},
                {"4. 广东推倒胡", "4. 广东推倒胡", "翻4张买马",
                 "・起手 13 张快节奏规则（可碰可杠不可吃），支持七对子、混/清一色",
                 "・每次胡牌后自动从牌墙尾部翻开 4 张【买马牌】",
                 "・翻出 1、5、9 或东风即算中马，每中 1 马总倍数直接叠加！",
                 "・初始筹码：30,000 分（负分破产结算）", {5, 150, 105, 255}},
                {"5. 四川血流", "5. 四川血流成河", "无限连胡",
                 "・108 张万筒条，开局定缺、刮风下雨实时收税",
                 "・胡牌后不离场，自动进入托管摸切并支持无限次连续胡牌！",
                 "・直到整副牌墙全部摸光才进行最终总算账，极度刺激！",
                 "・初始筹码：30,000 分（负分破产结算）", {147, 51, 234, 255}},
                {"6. 经典大众", "6. 经典大众麻将", "全国通用",
                 "・136 张全国通用标准规则，支持吃牌、碰牌、明暗杠与七对子",
                 "・无起胡番数限制，平胡、门清、箭刻、碰碰胡、清一色经典算番",
                 "・规则直观易上手，适合全家老少随时开一局休闲娱乐",
                 "・初始筹码：30,000 分（负分破产结算）", {13, 148, 136, 255}},
                {"7. 红中赖子", "7. 红中赖子麻将", "百搭・买马",
                 "・112 张极速牌局：108 张万筒条 + 4 张【红中】万能百搭赖子",
                 "・红中可替代任意一张牌凑顺刻或七对子（不可打出，起手4红中天胡）",
                 "・仅限自摸胡牌，胡牌后自动翻开 4 张奖马牌（1/5/9及红中中马翻倍）",
                 "・初始筹码：30,000 分（负分破产结算）", {220, 38, 38, 255}},
                {"8. 上海敲麻", "8. 上海敲麻", "花牌・敲牌",
                 "・144 张全副牌（含春夏秋冬梅兰竹菊 8 张花牌），摸花自动补牌",
                 "・独创【敲牌报听】机制：听牌后点击宣言敲牌锁定手牌，无敲不胡",
                 "・底花 1 花起算，叠加门清、自摸、清一色与补花，设 20 花勒子封顶",
                 "・初始筹码：30,000 分（负分破产结算）", {217, 119, 6, 255}},
                {"9. 天津麻将", "9. 天津麻将", "混儿・捉五魁",
                 "・136 张全副牌，开局翻出指示牌，下一张即为本局万能【混儿牌】",
                 "・支持天津招牌大胡：捉五魁(单吊五万)、混儿吊、一条龙、本混儿龙",
                 "・没混儿硬胡翻倍，自摸、杠开、清一色、碰碰胡全番型倍数叠加",
                 "・初始筹码：30,000 分（负分破产结算）", {29, 78, 216, 255}},
                {"10. 南昌麻将", "10. 江西南昌麻将", "上下精・德国",
                 "・136 张全副牌，开局翻出指示牌顺推【上精、下精】双万能百搭赖子",
                 "・支持江西招牌规则：德国(无精硬胡翻倍)、精吊(单吊精牌)、十三烂",
                 "・持精亮分(正精2分/副精1分)，满5精触发【冲关】精分直接翻倍！",
                 "・初始筹码：30,000 分（负分破产结算）", {180, 83, 9, 255}}
            };

            // 左侧：2 列紧凑玩法按钮矩阵（共 9 大玩法）
            for (int i = 0; i < totalModes; ++i) {
                int col = i % 2, row = i / 2;
                SDL_Rect bRect = {38 + col * 305, 148 + row * 68, 292, 58};
                bool sel = (menuTopFocus < 0 && menuCursor == i);

                SDL_SetRenderDrawColor(ren, sel ? 254 : 22, sel ? 243 : 78, sel ? 158 : 48, 255);
                SDL_RenderFillRect(ren, &bRect);
                SDL_SetRenderDrawColor(ren, sel ? 251 : 52, sel ? 191 : 145, sel ? 36 : 92, 255);
                SDL_RenderDrawRect(ren, &bRect);
                if (sel) {
                    SDL_Rect selIn = {bRect.x + 2, bRect.y + 2, bRect.w - 4, bRect.h - 4};
                    SDL_RenderDrawRect(ren, &selIn);
                }

                drawText(ren, fontBig, cards[i].shortName, bRect.x + 12, bRect.y + 15, sel ? cDark : cWhite);
                TTF_Font* tf = fontTag ? fontTag : fontSmall;
                int tw = 0, th = 0;
                TTF_SizeUTF8(tf, cards[i].tag.c_str(), &tw, &th); tw /= 2; th /= 2;
                int boxW = std::max(96, tw + 14);
                SDL_Rect tagBox = {bRect.x + bRect.w - boxW - 8, bRect.y + 16, boxW, 26};
                SDL_SetRenderDrawColor(ren, cards[i].tagCol.r, cards[i].tagCol.g, cards[i].tagCol.b, 255);
                SDL_RenderFillRect(ren, &tagBox);
                drawText(ren, tf, cards[i].tag, tagBox.x + (tagBox.w - tw) / 2, tagBox.y + (tagBox.h - th) / 2, cWhite);
            }

            // 右侧：当前选中玩法巨幕详情预览面板
            const auto& curCard = cards[menuCursor];
            SDL_Rect detailBox = {665, 152, 577, 525};
            SDL_SetRenderDrawColor(ren, 18, 68, 42, 255);
            SDL_RenderFillRect(ren, &detailBox);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &detailBox);

            drawText(ren, fontTitle, curCard.title, detailBox.x + 28, detailBox.y + 24, cGold);
            SDL_Rect bigTag = {detailBox.x + detailBox.w - 145, detailBox.y + 26, 120, 32};
            SDL_SetRenderDrawColor(ren, curCard.tagCol.r, curCard.tagCol.g, curCard.tagCol.b, 255);
            SDL_RenderFillRect(ren, &bigTag);
            drawText(ren, fontSmall, curCard.tag, bigTag.x + 15, bigTag.y + 6, cWhite);

            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderDrawLine(ren, detailBox.x + 28, detailBox.y + 74, detailBox.x + detailBox.w - 28, detailBox.y + 74);

            std::vector<std::string> fanTables = {
                "【算分公式】单家基数 = 300 + 总台数 × 200（自摸收3家，点炮赔2倍）\n【常见台数】底台1台 | 门清/自摸/三元刻各1台 | 杠开2台 | 碰碰胡/混一色4台 | 清一色8台",
                "【算分公式】1番1000 / 2番2000 / 3番4000 / 4番8000 / 5番满贯8000 / 6~7番跳满12000 / 8~10番倍满16000 / 13番+役满32000\n【常见役种】立直/一发/门清自摸/断幺/役牌/宝牌各1番 | 七对/对对2番 | 清一色6番(副露5番)",
                "【算分公式】基数 = 500 × 2^总番数（上限32倍，自摸3家均摊，点炮单赔）\n【番型加倍】平胡1倍 | 自摸/杠开/对对胡/带根各+1番 | 暗七对/清一色各+2番 | 刮风300/下雨600",
                "【算分公式】单家基数 = 600 × 总倍数（自摸收3家，点炮赔2倍）\n【倍数一览】平胡1倍 | 自摸/混一色/碰碰胡各+1倍 | 杠开/七对各+2倍 | 清一色+3倍 | 中1马+1倍",
                "【算分公式】基数 = 500 × 2^总番数（胡牌后自动托管连胡，直至摸光牌墙）\n【番型加倍】平胡1倍 | 自摸/杠开/对对胡/带根各+1番 | 暗七对/清一色各+2番 | 刮风300/下雨600",
                "【算分公式】单家基数 = 300 × 总番数（自摸收3家，点炮赔2倍）\n【常见番数】平胡1番 | 自摸/门清/箭刻各2番 | 杠开4番 | 碰碰胡/混一色6番 | 七对12番 | 清一色16番",
                "【算分公式】单家基数 = 500 × 总倍数（仅限自摸，三家均摊）\n【倍数一览】红中自摸2倍 | 无红中硬胡/杠开/七对各+2倍 | 清一色+3倍 | 四红中+6倍 | 中1马+1倍",
                "【算分公式】单家基数 = 300 × 总花数（20花勒子封顶6000/家，点炮赔2倍）\n【花数一览】底花1花+补花数 | 自摸1花 | 门清/杠开/箭刻2花 | 碰碰胡/混一色4花 | 清一色8花",
                "【算分公式】单家基数 = 400 × 总倍数（自摸收3家，点炮赔2倍）\n【倍数一览】自摸/杠开/混儿吊/硬胡/碰碰胡/混一色各×2 | 捉五魁/一条龙/清一色×4 | 本混儿龙/四混儿×8",
                "【算分公式】单家基数 = 400 × 总倍数 + 精牌奖励分（满5精冲关精分翻倍）\n【倍数与精分】德国无精/精吊/自摸/杠开/七对/碰碰/混一色各×2 | 清一色×4 | 正精+600/副精+300"
            };

            drawText(ren, fontBig, "【玩法规则与算分图鉴】", detailBox.x + 24, detailBox.y + 86, cCyan);
            TTF_Font* rf = fontTag ? fontTag : fontSmall;
            drawText(ren, rf, "右摇杆/滚轮滚动", detailBox.x + detailBox.w - 152, detailBox.y + 92, cGold);

            // 一体化圆角暗绿内框视口 (y: 274 ~ 536, 高 262px)
            SDL_Rect scrollBox = {detailBox.x + 24, detailBox.y + 122, detailBox.w - 48, 262};
            SDL_SetRenderDrawColor(ren, 12, 42, 26, 255); SDL_RenderFillRect(ren, &scrollBox);
            SDL_SetRenderDrawColor(ren, 52, 168, 105, 220); SDL_RenderDrawRect(ren, &scrollBox);

            static std::map<int, std::string> sCachedMergedDoc;
            auto dIt = sCachedMergedDoc.find(menuCursor);
            if (dIt == sCachedMergedDoc.end()) {
                dIt = sCachedMergedDoc.emplace(menuCursor, curCard.l1 + "\n" + curCard.l2 + "\n" + curCard.l3 + "\n" + curCard.l4 +
                                               "\n──────────────────────────────\n" +
                                               fanTables.at(std::min(menuCursor, (int)fanTables.size() - 1))).first;
            }
            const std::string& mergedDoc = dIt->second;

            // 静态缓存 10 种玩法的文档总高度，大厅零重复计算，恢复满帧 60FPS 丝滑顺畅
            static std::map<int, int> sCachedDocH;
            int wrapW = scrollBox.w - 34;
            auto hIt = sCachedDocH.find(menuCursor);
            if (hIt == sCachedDocH.end()) {
                int lineH = std::max(24, TTF_FontLineSkip(fontSmall) / 2);
                int totalLines = 1;
                std::string curSeg;
                for (size_t i = 0; i < mergedDoc.size(); ) {
                    unsigned char ch = (unsigned char)mergedDoc[i];
                    if (ch == '\n') { totalLines++; curSeg.clear(); i++; continue; }
                    size_t clen = (ch < 0x80) ? 1 : ((ch & 0xE0) == 0xC0 ? 2 : ((ch & 0xF0) == 0xE0 ? 3 : 4));
                    if (i + clen > mergedDoc.size()) clen = mergedDoc.size() - i;
                    std::string oneCh = mergedDoc.substr(i, clen);
                    int sw = 0, sh = 0;
                    TTF_SizeUTF8(fontSmall, (curSeg + oneCh).c_str(), &sw, &sh); sw /= 2;
                    if (!curSeg.empty() && sw > wrapW) { totalLines++; curSeg = oneCh; }
                    else curSeg += oneCh;
                    i += clen;
                }
                hIt = sCachedDocH.emplace(menuCursor, totalLines * lineH + 24).first;
            }
            int contentH = hIt->second;
            int maxDetailScr = std::max(0, contentH - scrollBox.h);

            // Switch / 手柄右摇杆拨动直接顺滑滚动右侧规则说明
            if (rStickUp) detailScroll = std::max(0, detailScroll - 12);
            if (rStickDown) detailScroll = std::min(maxDetailScr, detailScroll + 12);

#ifndef __SWITCH__
            int mx = 0, my = 0, winW = 1280, winH = 720;
            SDL_GetMouseState(&mx, &my);
            SDL_GetWindowSize(win, &winW, &winH);
            float logX = mx * 1280.0f / std::max(1, winW);
            if (logX >= 665.0f) {
                if (btnUp) detailScroll = std::max(0, detailScroll - 44);
                if (btnDown) detailScroll = std::min(maxDetailScr, detailScroll + 44);
            }
#endif
            if (touchTapped && touchX >= scrollBox.x && touchX <= scrollBox.x + scrollBox.w &&
                touchY >= scrollBox.y && touchY <= scrollBox.y + scrollBox.h && maxDetailScr > 0) {
                if (touchY < scrollBox.y + scrollBox.h / 2) detailScroll = std::max(0, detailScroll - 66);
                else detailScroll = std::min(maxDetailScr, detailScroll + 66);
                playSfx(gSfxPlay);
                touchTapped = false;
            }
            if (detailScroll > maxDetailScr) detailScroll = maxDetailScr;

            SDL_Rect textClip = {scrollBox.x + 8, scrollBox.y + 6, scrollBox.w - 22, scrollBox.h - 12};
            SDL_RenderSetClipRect(ren, &textClip);
            drawTextWrapped(ren, fontSmall, mergedDoc, scrollBox.x + 12, scrollBox.y + 10 - detailScroll, wrapW, cWhite);
            SDL_RenderSetClipRect(ren, nullptr);

            // 右侧金色滚动条轨道与滑块
            if (maxDetailScr > 0) {
                SDL_Rect trk = {scrollBox.x + scrollBox.w - 12, scrollBox.y + 6, 6, scrollBox.h - 12};
                SDL_SetRenderDrawColor(ren, 16, 52, 34, 255); SDL_RenderFillRect(ren, &trk);
                int thbH = std::max(28, (trk.h * scrollBox.h) / contentH);
                int thbY = trk.y + ((trk.h - thbH) * detailScroll) / maxDetailScr;
                SDL_Rect thb = {trk.x, thbY, trk.w, thbH};
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderFillRect(ren, &thb);
            }

            // 底部高对比度鎏金存档条与【清零】按钮 (y: 546 ~ 582，醒目清晰)
            const auto& rec = gModeSaves[menuCursor];
            SDL_Rect saveBar = {detailBox.x + 24, detailBox.y + 394, 426, 36};
            SDL_SetRenderDrawColor(ren, 58, 24, 32, 255); SDL_RenderFillRect(ren, &saveBar);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 240); SDL_RenderDrawRect(ren, &saveBar);
            std::string scStr = (rec.score <= 0) ? "已破产(0分)" : (std::to_string(rec.score) + " 分");
            std::string saveInfo = "★ 当前存档：" + scStr + "  |  战绩：" + std::to_string(rec.wins) + "胜 " + std::to_string(rec.losses) + "负";
            drawText(ren, fontSmall, saveInfo, saveBar.x + 12, saveBar.y + 7, cGold);

            SDL_Rect btnResetSave = {detailBox.x + 458, detailBox.y + 394, 94, 36};
            SDL_SetRenderDrawColor(ren, 153, 27, 27, 255); SDL_RenderFillRect(ren, &btnResetSave);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnResetSave);
            drawText(ren, fontSmall, "清零(X)", btnResetSave.x + 12, btnResetSave.y + 7, cWhite);

            // 最底部红色开局主按钮 (y: 592 ~ 658)，智能显示续玩或新开局 + 硬件绘制金黄实心播放三角
            bool hasSavedProg = (rec.wins > 0 || rec.losses > 0 || rec.score != 30000);
            SDL_Rect btnStart = {740, 592, 425, 66};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 255);
            SDL_RenderFillRect(ren, &btnStart);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &btnStart);
            SDL_Rect btnStartIn = {btnStart.x + 3, btnStart.y + 3, btnStart.w - 6, btnStart.h - 6};
            SDL_RenderDrawRect(ren, &btnStartIn);

            std::string startLbl = hasSavedProg ? "继续存档对局 (A)" : "立即开始对局 (A)";
            int stw = 0, sth = 0;
            TTF_SizeUTF8(fontTitle, startLbl.c_str(), &stw, &sth); stw /= 2; sth /= 2;
            int groupW = 26 + stw;
            int gx = btnStart.x + (btnStart.w - groupW) / 2;
            int gcy = btnStart.y + btnStart.h / 2;
            SDL_Vertex playTri[3] = {
                {(float)gx, (float)(gcy - 11), cGold, {0, 0}},
                {(float)gx, (float)(gcy + 11), cGold, {0, 0}},
                {(float)(gx + 18), (float)gcy, cGold, {0, 0}}
            };
            SDL_RenderGeometry(ren, nullptr, playTri, 3, nullptr, 0);
            drawText(ren, fontTitle, startLbl, gx + 26, btnStart.y + (btnStart.h - sth) / 2, cWhite);

            SDL_RenderPresent(ren);
            continue;
        }
        if (kDown & HidNpadButton_Minus) {
            if (!matchOverByBankrupt && gameMode >= 0 && gameMode < 12) {
                gModeSaves[gameMode] = {std::max(0, playerScore), std::max(0, ais.at(0).score), std::max(0, ais.at(1).score), std::max(0, ais.at(2).score), std::max(1, roundNum - 1), streakCount, totalWins, totalLosses, ais.at(0).charId, ais.at(1).charId, ais.at(2).charId};
                saveModeRecords();
            }
            gParticles.clear(); hasPausedGame = !matchOverByBankrupt; inMenu = true; playSfx(gSfxPlay); continue;
        }
        bool allow7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
        if (gameTopFocus >= 0) {
            if (btnLeft || btnRight) {
                gameTopFocus = (gameTopFocus == 0) ? 1 : 0;
                playSfx(gSfxPlay);
            }
            if (btnDown || (kDown & HidNpadButton_B)) {
                gameTopFocus = -1;
                playSfx(gSfxPlay);
            }
            if (kDown & HidNpadButton_A) {
                if (gameTopFocus == 0) { showSettings = true; settingsCursor = 0; confirmExitMode = false; }
                else { hasPausedGame = !matchOverByBankrupt; inMenu = true; menuTopFocus = -1; }
                gameTopFocus = -1;
                playSfx(gSfxPlay);
                continue;
            }
            btnUp = btnDown = btnLeft = btnRight = false;
            kDown = 0;
        } else if (phase == 0 && !playerHand.empty()) {
            if (hideSelfActionBtn || playerRiichiDeclared) selfBtnFocus = -1;

            bool hasCenterSpecialBtn = false;
            if (gameMode == 1 && playerMelds.empty() && !playerRiichiDeclared) {
                auto th = playerHand;
                if (!th.empty() && cursor < (int)th.size()) th.erase(th.begin() + cursor);
                if (playerScore >= 1000 && !getTenpaiTiles(th, true).empty()) hasCenterSpecialBtn = true;
            } else if (gameMode == 7 && !seatKnocked[3]) {
                auto th = playerHand;
                if (!th.empty() && cursor < (int)th.size()) th.erase(th.begin() + cursor);
                if (!getTenpaiTiles(th, false).empty()) hasCenterSpecialBtn = true;
            }

            // 检测当前自己回合是否弹出了【自摸胡/暗杠/加杠】双按钮
            bool hasSelfAct = false;
            if (!playerRiichiDeclared && !hideSelfActionBtn) {
                bool noVoid = !hasVoidTiles(playerHand, voidSuit.at(3));
                if (!justChiOrPeng && noVoid && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) hasSelfAct = true;
                else {
                    for (const auto& t : playerHand) {
                        if ((gameMode == 2 || gameMode == 4) && t.suit == voidSuit.at(3)) continue;
                        if (countTile(playerHand, t) == 4) { hasSelfAct = true; break; }
                    }
                    if (!hasSelfAct) {
                        for (const auto& m : playerMelds) {
                            if (m.type == 1 && hasTileVal(playerHand, m.tiles.at(0).suit, m.tiles.at(0).val)) { hasSelfAct = true; break; }
                        }
                    }
                }
            }
            if (!hasSelfAct && !hasCenterSpecialBtn) selfBtnFocus = -1;

            if (selfBtnFocus >= 0) {
                if (hasSelfAct && (btnLeft || btnRight)) {
                    selfBtnFocus = (selfBtnFocus == 0) ? 1 : 0;
                    playSfx(gSfxPlay);
                }
                if (btnDown || (kDown & HidNpadButton_B)) {
                    selfBtnFocus = -1;
                    playSfx(gSfxPlay);
                }
                if (btnUp) {
                    selfBtnFocus = -1;
                    gameTopFocus = 0; // 继续按【上】前往顶部【游戏设置】
                    playSfx(gSfxPlay);
                }
                if (kDown & HidNpadButton_A) {
                    if (hasCenterSpecialBtn && !hasSelfAct) {
                        kDown |= HidNpadButton_ZR; // 确认执行【宣言敲牌！】或【宣言立直】
                    } else if (selfBtnFocus == 0) {
                        bool noVoid = !hasVoidTiles(playerHand, voidSuit.at(3));
                        if (!justChiOrPeng && noVoid && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) kDown |= HidNpadButton_Y;
                        else kDown |= HidNpadButton_L;
                    } else {
                        hideSelfActionBtn = true;
                        playSfx(gSfxPlay);
                    }
                    selfBtnFocus = -1;
                    touchTapped = false;
                }
                btnUp = btnDown = btnLeft = btnRight = false;
            } else if (btnUp) {
                if (hasSelfAct || hasCenterSpecialBtn) {
                    selfBtnFocus = 0; // 优先聚焦【宣言敲牌/立直】或【自摸/暗杠】按钮
                } else {
                    gameTopFocus = 0;
                }
                playSfx(gSfxPlay);
                btnUp = false;
            } else if (kDown & HidNpadButton_B) {
                gameTopFocus = 1; // 牌局中无弹窗时按遥控器【返回键】聚焦右上角【返回大厅】
                statusMsg = "已选中右上角按钮：左右切换，按确认执行，按【下】或【返回】回到牌局";
                playSfx(gSfxPlay);
            }
        }
             if (phase == 3) {
                 if (kDown & HidNpadButton_B) {
                     hideWinPanelForReview = !hideWinPanelForReview;
                     playSfx(gSfxPlay);
                 }
                 if (touchTapped && !hideWinPanelForReview && touchX >= 966 && touchX <= 1004 && touchY >= 206 && touchY <= 242) {
                     hideWinPanelForReview = true;
                     playSfx(gSfxPlay);
                     touchTapped = false;
                 }
                 if (touchTapped && hideWinPanelForReview && touchY >= 672 && touchY <= 714) {
                     if (touchX >= 370 && touchX <= 610) {
                         hideWinPanelForReview = false;
                         playSfx(gSfxPlay);
                         touchTapped = false;
                     } else if (touchX >= 640 && touchX <= 880) {
                         kDown |= HidNpadButton_R;
                         touchTapped = false;
                     }
                 }
                 int totalLogItems = (int)xuezhanLogs.size();
                 int maxScroll = std::max(0, totalLogItems - 3);
                 if (btnLeft || btnRight) {
                     winBtnFocus = (winBtnFocus == 0) ? 1 : 0;
                     playSfx(gSfxPlay);
                 }
                 if (btnUp) {
                     if (!showWallReview && !matchOverByBankrupt && (gameMode == 2 || gameMode == 4) && winLogScroll > 0) {
                         winLogScroll--;
                         playSfx(gSfxPlay);
                     } else {
                         gameTopFocus = 0;
                         playSfx(gSfxPlay);
                     }
                 }
                 if (btnDown) {
                     if (!showWallReview && !matchOverByBankrupt && (gameMode == 2 || gameMode == 4) && winLogScroll < maxScroll) {
                         winLogScroll++;
                         playSfx(gSfxPlay);
                     }
                 }
                 if (touchTapped && !showWallReview && !matchOverByBankrupt && (gameMode == 2 || gameMode == 4) && maxScroll > 0 &&
                     touchX >= 315 && touchX <= 965 && touchY >= 225 && touchY <= 365) {
                     if (touchY < 295) winLogScroll = std::max(0, winLogScroll - 1);
                     else winLogScroll = std::min(maxScroll, winLogScroll + 1);
                     playSfx(gSfxPlay);
                     touchTapped = false;
                 }
                 if (kDown & HidNpadButton_A) {
                     if (winBtnFocus == 0) {
                         showWallReview = !showWallReview;
                         playSfx(gSfxPlay);
                     } else {
                         kDown |= HidNpadButton_R;
                     }
                 }
                 if (touchTapped && touchY >= 452 && touchY <= 498) {
                     if (touchX >= 370 && touchX <= 610) {
                         winBtnFocus = 0;
                         showWallReview = !showWallReview;
                         playSfx(gSfxPlay);
                         touchTapped = false;
                     } else if (touchX >= 640 && touchX <= 880) {
                         winBtnFocus = 1;
                         kDown |= HidNpadButton_R;
                         touchTapped = false;
                     }
                 }
                 if (kDown & HidNpadButton_X) {
                     showWallReview = !showWallReview;
                     playSfx(gSfxPlay);
                 }
             }
     if (phase == 3 && (kDown & HidNpadButton_R)) startNewGame((kHeld & HidNpadButton_L) != 0);

        if (pendingPlayerDraw && (!gHandAnim.active || gHandAnim.mode != 0)) {
            pendingPlayerDraw = false;
            playerDrawAndEnterTurn(false);
        }
        if (phase == 5) {
            Uint32 el = SDL_GetTicks() - diceAnimStart;
            if (el < 1500) {
                if ((el / 75) % 2 == 0) {
                    dice1 = 1 + (std::rand() % 6);
                    dice2 = 1 + (std::rand() % 6);
                }
            } else if (el < 2400) {
                if (diceNeedPickDealer) {
                    dealerSeat = (dice1 + dice2) % 4;
                    diceNeedPickDealer = false;
                }
                std::string dName = (dealerSeat == 3) ? "你" : ais.at(dealerSeat).name;
                statusMsg = "掷出 " + std::to_string(dice1 + dice2) + " 点！本局由【" + dName + "】坐庄";
            } else {
                if (gameMode == 2 || gameMode == 4) {
                    phase = 4;
                } else if (dealerSeat == 3) {
                    playerDrawAndEnterTurn(false);
                    statusMsg = "【你坐庄】掷出 " + std::to_string(dice1 + dice2) + " 点，请出牌！";
                } else {
                    drawWithFlowerReplace(ais.at(dealerSeat).hand, dealerSeat);
                    turn = dealerSeat; phase = 1; aiTimer = SDL_GetTicks();
                    statusMsg = "掷出 " + std::to_string(dice1 + dice2) + " 点，由【" + ais.at(dealerSeat).name + "】坐庄先出牌...";
                }
            }
        }
        if (phase == 4) {
            if (touchTapped) {
                for (int s = 0; s < 3; ++s) {
                    SDL_Rect btn = {290 + 45 + s * 210, 210 + 108, 190, 82};
                    if (touchX >= btn.x && touchX <= btn.x + btn.w && touchY >= btn.y && touchY <= btn.y + btn.h) {
                        dingQueCursor = s;
                        kDown |= HidNpadButton_A;
                    }
                }
            }
            if (btnLeft) { dingQueCursor = (dingQueCursor + 2) % 3; playSfx(gSfxPlay); }
            if (btnRight) { dingQueCursor = (dingQueCursor + 1) % 3; playSfx(gSfxPlay); }
         if (kDown & HidNpadButton_A) {
             voidSuit.at(3) = dingQueCursor;
             kDown &= ~HidNpadButton_A;
             touchTapped = false;
             playSfx(gSfxPlay);
             if (dealerSeat == 3) {
                 playerDrawAndEnterTurn(false);
             } else {
                 drawWithFlowerReplace(ais.at(dealerSeat).hand, dealerSeat);
                 turn = dealerSeat; phase = 1; aiTimer = SDL_GetTicks();
                 statusMsg = "定缺完成！由庄家【" + ais.at(dealerSeat).name + "】先出牌...";
             }
         }
        }

        if (phase == 0 && !playerHand.empty()) {
            if (touchTapped && !hideSelfActionBtn && touchY >= 460 && touchY <= 510) {
                if (touchX >= 420 && touchX <= 615) {
                    bool noVoid = !hasVoidTiles(playerHand, voidSuit.at(3));
                    if (noVoid && canSeatWin(playerHand, allow7)) kDown |= HidNpadButton_Y;
                    else kDown |= HidNpadButton_L;
                    touchTapped = false;
                } else if (touchX >= 645 && touchX <= 810) {
                    hideSelfActionBtn = true;
                    playSfx(gSfxPlay);
                    touchTapped = false;
                }
            }
        if (playerHand.size() > 2) singleWaitAuto = false;
        bool isPlayerLockedAuto = !playerHand.empty() && (
            (gameMode == 4 && playerXueliuAuto) ||
            (gameMode == 1 && playerRiichiDeclared) ||
            (gameMode == 7 && seatKnocked[3]) ||
            (singleWaitAuto && playerHand.size() <= 2)
        );
        if (phase == 0 && isPlayerLockedAuto) {
            bool validTileCount = (!justChiOrPeng && (playerHand.size() % 3 == 2));
            bool noVoid = !hasVoidTiles(playerHand, voidSuit.at(3));
            bool canSelfHu = validTileCount && noVoid && canSeatWin(playerHand, allow7);
            static Uint32 lockAutoTick = 0;
            if (lockAutoTick == 0) lockAutoTick = SDL_GetTicks();
            Uint32 waitMs = (singleWaitAuto && !(gameMode == 4 && playerXueliuAuto) && !playerRiichiDeclared && !(gameMode == 7 && seatKnocked[3])) ? 1800 : 650;
            if (canSelfHu && singleWaitAuto && !(gameMode == 4 && playerXueliuAuto)) {
                singleWaitAuto = false;
                lockAutoTick = 0;
                statusMsg = "★单吊自摸！已自动停止挂机，请点击【自摸胡！】确认胡牌";
            } else if (SDL_GetTicks() - lockAutoTick >= waitMs) {
                lockAutoTick = 0;
                if (canSelfHu && gameMode == 4 && playerXueliuAuto) {
                    kDown |= HidNpadButton_Y;
                } else {
                    cursor = (int)playerHand.size() - 1;
                    kDown |= HidNpadButton_A;
                }
            }
        }
           if (touchTapped && touchY >= 535 && touchY <= 705) {
                int calcX = 118 + (playerMelds.empty() ? 0 : (playerMelds.size() == 1 ? 175 : 352));
                bool hasDrawn = (playerHand.size() % 3 == 2);
                int cGap = 2;
                int avW = 1190 - calcX - (hasDrawn ? 18 : 0);
                int cW = std::min(64, avW / std::max(1, (int)playerHand.size()) - cGap);
                int totW = (int)playerHand.size() * (cW + cGap) - cGap + (hasDrawn ? 18 : 0);
                calcX += std::max(0, (1190 - calcX - totW) / 2);
                for (int i = 0; i < (int)playerHand.size(); ++i) {
                    int gap = (hasDrawn && i == (int)playerHand.size() - 1) ? 18 : 0;
                    int tx1 = calcX + i * (cW + cGap) + gap;
                    int tx2 = tx1 + cW + (i + 1 < (int)playerHand.size() ? cGap : 4);
                    if (touchX >= tx1 && touchX <= tx2) {
                        if (cursor == i || playerRiichiDeclared) kDown |= HidNpadButton_A;
                        else { cursor = i; playSfx(gSfxPlay); }
                        break;
                    }
                }
            }
            if (cursor < 0 || cursor >= (int)playerHand.size()) cursor = std::max(0, (int)playerHand.size() - 1);
            if (!playerRiichiDeclared && !(gameMode == 7 && seatKnocked[3])) {
                if (btnLeft) cursor = (cursor - 1 + (int)playerHand.size()) % (int)playerHand.size();
                if (btnRight) cursor = (cursor + 1) % (int)playerHand.size();
            } else {
                cursor = (int)playerHand.size() - 1;
            }
            bool noVoidLeft = !hasVoidTiles(playerHand, voidSuit.at(3));

            if (gameMode == 1 && !playerRiichiDeclared && (kDown & HidNpadButton_ZR)) {
                bool menQing = true;
                for (const auto& m : playerMelds) if (m.type != 3) menQing = false;
                auto tempHand = playerHand;
                tempHand.erase(tempHand.begin() + cursor);
                if (menQing && playerScore >= 1000 && !getTenpaiTiles(tempHand, true).empty()) {
                    playerRiichiDeclared = true; playerIppatsu = true; playerScore -= 1000;
                    playPlayerActionVoice(4, gSfxRiichi);
                    Tile out = playerHand.at(cursor);
                    playerHand.erase(playerHand.begin() + cursor);
                    seatDiscards[3].push_back(out); lastDiscardSeat = 3; triggerHandSlap(3, &out, gLastSelectedCardX);
                    std::sort(playerHand.begin(), playerHand.end());
                    if (!tryAIReactions(out, 3)) {
                        turn = nextActiveSeat(3); phase = 1; aiTimer = SDL_GetTicks();
                        statusMsg = "(立直宣言！) 投入1000点立直棒，等待牌友出牌...";
                    }
                } else {
                    statusMsg = "无法立直(需门前清、点数>=1000且打出当前牌后听牌)";
                }
            } else if (gameMode == 7 && !seatKnocked[3] && (kDown & HidNpadButton_ZR)) {
                auto tempHand = playerHand;
                tempHand.erase(tempHand.begin() + cursor);
                if (!getTenpaiTiles(tempHand, false).empty()) {
                    seatKnocked[3] = true;
                    playPlayerActionVoice(5, gSfxKnock);
                    Tile out = playerHand.at(cursor);
                    playerHand.erase(playerHand.begin() + cursor);
                    seatDiscards[3].push_back(out); lastDiscardSeat = 3; triggerHandSlap(3, &out, gLastSelectedCardX);
                    std::sort(playerHand.begin(), playerHand.end());
                    if (!tryAIReactions(out, 3)) {
                        turn = nextActiveSeat(3); phase = 1; aiTimer = SDL_GetTicks();
                        statusMsg = "(敲牌成功！) 已锁定听牌，等待自摸或点炮胡牌...";
                    }
                } else {
                    statusMsg = "无法敲牌(打出当前牌后必须处于听牌状态)";
                }
            } else if (!justChiOrPeng && (kDown & HidNpadButton_Y) && noVoidLeft && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) {
                playPlayerActionVoice(3, gSfxHu);
                int paramExtra = (gameMode == 7) ? (int)seatFlowers[3].size() : streakCount;
                Tile selfWinTile = playerHand.empty() ? Tile{0,1,""} : playerHand.back();
                WinResult myRes = evaluateWinFull(3, "你", playerHand, playerMelds, gameMode, true, justDidGang,
                                                  playerRiichiDeclared, playerIppatsu, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), -1, paramExtra, wall);
                if (gameMode == 4) myRes.title = "(血流自摸) 你自己摸到【" + selfWinTile.label + "】连胡！";
                handleSeatWin(myRes, true, -1);
            } else if (!playerRiichiDeclared && !(gameMode == 7 && seatKnocked[3]) && !(gameMode == 4 && playerXueliuAuto) && (kDown & HidNpadButton_L)) {
                bool didGang = false;
                bool isAnGang = false;
                Tile gangTile{0, 1, ""};
                for (size_t i = 0; i < playerHand.size(); ++i) {
                    Tile cand = playerHand.at(i);
                    if ((gameMode == 2 || gameMode == 4) && cand.suit == voidSuit.at(3)) continue;
                    if (gameMode == 6 && cand.suit == 3 && cand.val == 5) continue;
                    if (gameMode == 8 && cand == tjHunTile) continue;
                    if (gameMode == 9 && (cand == ncUpJing || cand == ncDnJing)) continue;
                    if (countTile(playerHand, cand) == 4) {
                        gangTile = cand;
                        didGang = true; isAnGang = true;
                        break;
                    }
                }
                if (didGang) {
                    for (int k = 0; k < 4; ++k) removeOneTile(playerHand, gangTile.suit, gangTile.val);
                    playerMelds.push_back({3, {gangTile, gangTile, gangTile, gangTile}});
                } else {
                    for (auto& m : playerMelds) {
                        Tile firstTile = m.tiles.at(0);
                        if (m.type == 1 && hasTileVal(playerHand, firstTile.suit, firstTile.val)) {
                            removeOneTile(playerHand, firstTile.suit, firstTile.val);
                            m.type = 2;
                            m.tiles = {firstTile, firstTile, firstTile, firstTile};
                            didGang = true; isAnGang = false;
                            break;
                        }
                    }
                }
                if (didGang) {
                    playPlayerActionVoice(2, gSfxGang);
                    applySichuanGangMoney(3, isAnGang);
                    playerDrawAndEnterTurn(true);
                    statusMsg = ((gameMode == 2 || gameMode == 4) ? "刮风下雨收税成功！" : "开杠补牌成功！") + std::string("请选择一张打出");
                }
            } else if (kDown & HidNpadButton_A) {
                Tile out = playerHand.at(cursor);
                if (gameMode == 6 && out.suit == 3 && out.val == 5) {
    statusMsg = "【红中规则】红中为万能百搭赖子牌，不可打出！";
} else if (gameMode == 8 && out == tjHunTile) {
    statusMsg = "【天津规则】本局混儿牌【" + tjHunTile.label + "】为万能百搭，不可打出！";
} else if ((gameMode == 2 || gameMode == 4) && !noVoidLeft && out.suit != voidSuit.at(3)) {
                    statusMsg = "【四川规则】手里还有定缺【" + suitNameCN(voidSuit.at(3)) + "】，必须先打完定缺牌！";
                } else {
                playerHand.erase(playerHand.begin() + cursor);
                seatDiscards[3].push_back(out); lastDiscardSeat = 3; triggerHandSlap(3, &out, gLastSelectedCardX);
                    playSfx(gSfxPlay); playDealerTileVoice(out);
                    justDidGang = false;
                    if (playerRiichiDeclared) playerIppatsu = false;
                    std::sort(playerHand.begin(), playerHand.end());
                    if (cursor >= (int)playerHand.size()) cursor = std::max(0, (int)playerHand.size() - 1);

                    if (!tryAIReactions(out, 3)) {
                        turn = nextActiveSeat(3); phase = 1; aiTimer = SDL_GetTicks();
                        statusMsg = "等待牌友出牌...";
                    }
                }
            }
        } else if (phase == 1) {
            if (turn < 0 || turn >= 3 || hasWonSeat.at(turn)) {
                turn = nextActiveSeat(turn);
                if (turn == 3) playerDrawAndEnterTurn(false);
                else aiTimer = SDL_GetTicks();
            } else if (SDL_GetTicks() - aiTimer >= (Uint32)(gPlaySpeedMode == 0 ? 2300 : (gPlaySpeedMode == 2 ? 900 : 1500))) {
                AIPlayer& ai = ais.at(turn);
                bool wasSkipDraw = aiSkipDrawNextTurn;
                aiSkipDrawNextTurn = false;
                if (!wasSkipDraw) {
                    size_t expectedStand = (ai.melds.size() <= 4) ? (13 - ai.melds.size() * 3) : 1;
                    while (ai.hand.size() > expectedStand) ai.hand.pop_back();
                }
                if (!wasSkipDraw && !drawWithFlowerReplace(ai.hand, turn)) {
                    phase = 3;
                    hasWinPanel = true; winBtnFocus = 1;
                    if ((gameMode == 2 || gameMode == 4) && !xuezhanLogs.empty()) {
                        lastWinResult = {3, std::string(gameMode == 4 ? "四川血流成河" : "四川血战到底") + "・牌墙摸完总结算", xuezhanLogs.back(), {0, 0, 0, 0}, {}, 0};
                    } else {
                        for (int s = 0; s < 3; ++s) std::sort(ais.at(s).hand.begin(), ais.at(s).hand.end());
                        lastWinResult = {3, "本局流局结算", "牌墙已全部摸完，无人胡牌（本局不计盈亏）", {0, 0, 0, 0}, {}, 0};
                    }
                    statusMsg = "流局！牌堆已摸完，点击下方按钮继续下一局";
                } else {
                    bool aiDidSelfGang = false;
                    Tile aiGangTile{0, 1, ""};
                    if (!(gameMode == 7 && seatKnocked[turn]) && !(gameMode == 4 && aiXueliuAuto[turn])) {
                        for (size_t i = 0; i < ai.hand.size(); ++i) {
                            Tile cand = ai.hand.at(i);
                            if ((gameMode == 2 || gameMode == 4) && cand.suit == voidSuit.at(turn)) continue;
                            if (gameMode == 6 && cand.suit == 3 && cand.val == 5) continue;
                            if (gameMode == 8 && cand == tjHunTile) continue;
                    if (gameMode == 9 && (cand == ncUpJing || cand == ncDnJing)) continue;
                            if (countTile(ai.hand, cand) == 4 && !wall.empty()) {
                                aiGangTile = cand;
                                aiDidSelfGang = true;
                                break;
                            }
                        }
                    }
                    if (aiDidSelfGang) {
                        for (int k = 0; k < 4; ++k) removeOneTile(ai.hand, aiGangTile.suit, aiGangTile.val);
                        ai.melds.push_back({3, {aiGangTile, aiGangTile, aiGangTile, aiGangTile}});
                        ai.bubble = ai.gangLine;
                        playAiActionVoice(ai, ai.gangVoice, "gang", gSfxGang ? gSfxGang : gSfxPlay, true);
                        playerIppatsu = false; applySichuanGangMoney(turn, true);
                        drawWithFlowerReplace(ai.hand, turn);
                    }
                   if (!aiDidSelfGang && !wall.empty() && !(gameMode == 7 && seatKnocked[turn]) && !(gameMode == 4 && aiXueliuAuto[turn])) {
                        for (auto& m : ai.melds) {
                            Tile ft = m.tiles.at(0);
                            if (m.type == 1 && hasTileVal(ai.hand, ft.suit, ft.val)) {
                                removeOneTile(ai.hand, ft.suit, ft.val);
                                m.type = 2; m.tiles = {ft, ft, ft, ft};
                                ai.bubble = ai.gangLine;
                                playAiActionVoice(ai, ai.gangVoice, "gang", gSfxGang ? gSfxGang : gSfxPlay, true);
                                playerIppatsu = false; applySichuanGangMoney(turn, false);
                                drawWithFlowerReplace(ai.hand, turn);
                                aiDidSelfGang = true; break;
                            }
                        }
                    }

                    bool aiNoVoid = !hasVoidTiles(ai.hand, voidSuit.at(turn));
                    if (gameMode == 7 && !seatKnocked[turn] && aiNoVoid && canSeatWin(ai.hand, allow7)) {
                        seatKnocked[turn] = true;
                        ai.bubble = ai.knockLine;
                    }
                    if (aiNoVoid && (gameMode != 7 || seatKnocked[turn]) && canSeatWin(ai.hand, allow7)) {
                        ai.bubble = "【自摸！】" + ai.huLine;
                        playAiActionVoice(ai, ai.huVoice, "hu", gSfxHu, true);
                        int paramExtra = (gameMode == 7) ? (int)seatFlowers[turn].size() : 0;
                        handleSeatWin(evaluateWinFull(turn, ai.name, ai.hand, ai.melds, gameMode, true, aiDidSelfGang,
                                                      false, false, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), -1, paramExtra, wall), true, -1);
                    } else {
                        int dropIdx = (gameMode == 4 && aiXueliuAuto[turn]) ? ((int)ai.hand.size() - 1) : pickAIDiscard(ai.hand, voidSuit.at(turn), (gameMode == 6 ? 3 : (gameMode == 8 ? tjHunTile.suit : -1)), (gameMode == 6 ? 5 : (gameMode == 8 ? tjHunTile.val : -1)));
                        Tile out = ai.hand.at(dropIdx);
                        ai.hand.erase(ai.hand.begin() + dropIdx);
                        seatDiscards[turn].push_back(out); lastDiscardSeat = turn; triggerHandSlap(turn, &out);
                      if (gameMode == 7 && !seatKnocked[turn] && !getTenpaiTiles(ai.hand, false).empty()) {
                            seatKnocked[turn] = true;
                            ai.bubble = ai.knockLine;
                            playAiActionVoice(ai, ai.knockVoice, "knock", gSfxKnock ? gSfxKnock : gSfxPlay, true);
                        }

                        if (aiDidSelfGang) {
                            ai.hand.insert(ai.hand.begin() + dropIdx, out);
                            seatDiscards[turn].pop_back();
                            gHandAnim.active = false;
                            aiSkipDrawNextTurn = true;
                            aiTimer = SDL_GetTicks();
                            statusMsg = ai.name + " 开杠补牌，准备出牌...";
                        } else {
                            playAiTileVoice(ai, out);

                            static Uint32 sLastAiChatTick = 0;
                            Uint32 nowChatTick = SDL_GetTicks();
                            if (!Mix_Playing(1) && !Mix_Playing(2) && (nowChatTick - sLastAiChatTick >= 10000) && (std::rand() % 100 < 18)) {
                                sLastAiChatTick = nowChatTick;
                                int lineIdx = std::rand() % (int)ai.lines.size();
                                ai.bubble = ai.lines.at(lineIdx);
                                playAiActionVoice(ai, ai.lineVoices.at(lineIdx), std::to_string(lineIdx + 1), nullptr, false, 2);
                            } else {
                                if (ai.charId == 0) ai.bubble = "打一张【" + out.label + "】~";
                                else if (ai.charId == 1) ai.bubble = "出牌，【" + out.label + "】。";
                                else if (ai.charId == 2) ai.bubble = "接招吧，【" + out.label + "】！";
                                else if (ai.charId == 3) ai.bubble = "哼，就打这张【" + out.label + "】！";
                                else if (ai.charId == 4) ai.bubble = "嗯...老夫出一张【" + out.label + "】。";
                                else ai.bubble = "打、打出【" + out.label + "】...";
                            }
                        }
                        int whoDiscarded = turn;
                        turn = nextActiveSeat(turn);
                        bool playerCanHuNow = false;
                        if (!hasWonSeat.at(3)) {
                            bool a7 = (gameMode == 1 || gameMode == 2 || gameMode == 3 || gameMode == 4 || gameMode == 5);
                            bool noV = !hasVoidTiles(playerHand, voidSuit.at(3));
                            auto tw = playerHand; tw.push_back(out);
                            if (noV && (gameMode != 7 || seatKnocked[3]) && canSeatWin(tw, a7)) {
                                if (gameMode != 1 || checkHasValidRiichiYaku(tw, playerMelds, false, playerRiichiDeclared)) playerCanHuNow = true;
                            }
                        }
                        if (!playerCanHuNow && tryAIHuOnly(out, whoDiscarded)) {
                            // AI 截胡优先于玩家碰/杠/吃，直接触发 AI 胡牌
                        } else if (!checkPlayerReactions(out, whoDiscarded)) {
                            if (!tryAIReactions(out, whoDiscarded)) {
                                if (turn == 3) {
                                    pendingPlayerDraw = true;
                                } else {
                                    aiTimer = SDL_GetTicks();
                                }
                            }
                        }
                    }
                }
            }
        } else if (phase == 2) {
            // 动态构建当前所有可用的独立按钮列表：1=胡, 2=明杠, 3=碰, 10+i=第i种吃法, 0=取消/过
            std::vector<int> rActions;
            if (optHu) rActions.push_back(1);
            if (optGang) rActions.push_back(2);
            if (optPeng) rActions.push_back(3);
            for (int ci = 0; ci < (int)optChis.size(); ++ci) rActions.push_back(10 + ci);
            rActions.push_back(0); // 最右侧固定为【取消 / 过】

            if (reactBtnCursor >= (int)rActions.size()) reactBtnCursor = 0;

            if (btnLeft) {
                reactBtnCursor = (reactBtnCursor - 1 + (int)rActions.size()) % (int)rActions.size();
                playSfx(gSfxPlay);
            }
            if (btnRight) {
                reactBtnCursor = (reactBtnCursor + 1) % (int)rActions.size();
                playSfx(gSfxPlay);
            }

            int btnW = 148, gap = 14;
            int totalW = (int)rActions.size() * btnW + ((int)rActions.size() - 1) * gap;
            int startX = 640 - totalW / 2;

            if (touchTapped && touchY >= 455 && touchY <= 510) {
                for (int idx = 0; idx < (int)rActions.size(); ++idx) {
                    int bx = startX + idx * (btnW + gap);
                    if (touchX >= bx && touchX <= bx + btnW) {
                        reactBtnCursor = idx;
                        kDown |= HidNpadButton_A;
                        touchTapped = false;
                        break;
                    }
                }
            }

            int chosenAct = -1;
            if (kDown & HidNpadButton_Y) chosenAct = optHu ? 1 : -1;
            else if (kDown & HidNpadButton_L) chosenAct = optGang ? 2 : -1;
            else if (kDown & HidNpadButton_X) chosenAct = optPeng ? 3 : -1;
            else if (kDown & HidNpadButton_B) chosenAct = 0;
            else if (kDown & HidNpadButton_A) chosenAct = rActions.at(reactBtnCursor);

            if (chosenAct == 1 && optHu) {
                playerHand.push_back(lastDiscard);
                if (lastDiscardFrom >= 0 && lastDiscardFrom < 3) {
                    ais.at(lastDiscardFrom).bubble = ais.at(lastDiscardFrom).loseLine;
                    playAiActionVoice(ais.at(lastDiscardFrom), ais.at(lastDiscardFrom).loseVoice, "lose", gSfxHu, true);
                } else {
                    playPlayerActionVoice(3, gSfxHu);
                }
                handleSeatWin(evaluateWinFull(3, "你", playerHand, playerMelds, gameMode, false, false,
                                              playerRiichiDeclared, playerIppatsu, (gameMode == 9 ? ncUpJing : (gameMode == 8 ? tjHunTile : actualDora)), lastDiscardFrom, ((gameMode == 7) ? (int)seatFlowers[3].size() : streakCount), wall), false, lastDiscardFrom);
            } else if (chosenAct == 2 && optGang) {
                if (lastDiscardFrom >= 0 && lastDiscardFrom < 4 && !seatDiscards[lastDiscardFrom].empty()) {
                    seatDiscards[lastDiscardFrom].pop_back();
                    lastDiscardSeat = -1;
                }
                for (int k = 0; k < 3; ++k) removeOneTile(playerHand, lastDiscard.suit, lastDiscard.val);
                playerMelds.push_back({2, {lastDiscard, lastDiscard, lastDiscard, lastDiscard}});
                playPlayerActionVoice(2, gSfxGang);
                applySichuanGangMoney(3, false);
                playerDrawAndEnterTurn(true);
                statusMsg = ((gameMode == 2 || gameMode == 4) ? "刮风明杠收税并补牌！" : "明杠成功并补牌！") + std::string("请打出一张牌");
            } else if (chosenAct == 3 && optPeng) {
                if (lastDiscardFrom >= 0 && lastDiscardFrom < 4 && !seatDiscards[lastDiscardFrom].empty()) {
                    seatDiscards[lastDiscardFrom].pop_back();
                    lastDiscardSeat = -1;
                }
                removeOneTile(playerHand, lastDiscard.suit, lastDiscard.val);
                removeOneTile(playerHand, lastDiscard.suit, lastDiscard.val);
                playerMelds.push_back({1, {lastDiscard, lastDiscard, lastDiscard}});
                playPlayerActionVoice(1, gSfxPeng);
                std::sort(playerHand.begin(), playerHand.end());
                updatePlayerDiscardHint(); turn = 3; phase = 0; justDidGang = false; justChiOrPeng = true;
                statusMsg = "碰牌成功！请选择一张牌打出";
            } else if (chosenAct >= 10 && !optChis.empty()) {
                int ci = std::min(chosenAct - 10, (int)optChis.size() - 1);
                if (lastDiscardFrom >= 0 && lastDiscardFrom < 4 && !seatDiscards[lastDiscardFrom].empty()) {
                    seatDiscards[lastDiscardFrom].pop_back();
                    lastDiscardSeat = -1;
                }
                auto pairV = optChis.at(ci);
                removeOneTile(playerHand, lastDiscard.suit, pairV.first);
                removeOneTile(playerHand, lastDiscard.suit, pairV.second);
                std::vector<Tile> meldTiles = {
                    {lastDiscard.suit, pairV.first, makeTileLabel(lastDiscard.suit, pairV.first)},
                    lastDiscard,
                    {lastDiscard.suit, pairV.second, makeTileLabel(lastDiscard.suit, pairV.second)}
                };
                std::sort(meldTiles.begin(), meldTiles.end());
                playerMelds.push_back({0, meldTiles});
                playPlayerActionVoice(0, gSfxChi);
                std::sort(playerHand.begin(), playerHand.end());
                updatePlayerDiscardHint(); turn = 3; phase = 0; justDidGang = false; justChiOrPeng = true;
                statusMsg = "吃牌成功！请选择一张牌打出";
            } else if (chosenAct == 0) {
                if (!tryAIReactions(lastDiscard, lastDiscardFrom)) {
                    if (turn == 3) playerDrawAndEnterTurn(false);
                    else { phase = 1; aiTimer = SDL_GetTicks(); statusMsg = "等待牌友出牌..."; }
                }
            }
        }
        SDL_Color bgCol = {20, 83, 45, 255};
        if (gThemeMode == 1) {
            bgCol = {52, 22, 28, 255};
        } else {
            if (gameMode == 1) bgCol = {18, 65, 75, 255};
            else if (gameMode == 2) bgCol = {75, 28, 32, 255};
            else if (gameMode == 3) bgCol = {28, 52, 88, 255};
            else if (gameMode == 4) bgCol = {62, 24, 68, 255};
            else if (gameMode == 5) bgCol = {22, 74, 58, 255};
        }
        SDL_SetRenderDrawColor(ren, bgCol.r, bgCol.g, bgCol.b, 255);
        SDL_RenderClear(ren);

        SDL_Color cWhite = {255, 255, 255, 255}, cYellow = {253, 224, 71, 255};
        SDL_Color cDark = {20, 20, 20, 255}, cCyan = {103, 232, 249, 255}, cGold = {251, 191, 36, 255};

        drawText(ren, fontSmall, statusMsg, 25, 8, cYellow);
        std::string topRight = "第" + std::to_string(roundNum) + "局(胜" + std::to_string(totalWins) + "/负" + std::to_string(totalLosses) +
                               ") | 点数:" + std::to_string(playerScore);
        drawText(ren, fontSmall, topRight, 540, 8, cGold);

        auto getAiAvatar = [&](int aiIdx) -> SDL_Texture* {
            int cid = ais.at(aiIdx).charId;
            SDL_Texture* cur = aiNormal.at(cid);
            if (phase == 3 && hasWinPanel && lastWinResult.scoreDeltas.size() >= 4) {
                if (lastWinResult.scoreDeltas.at(aiIdx) > 0 && aiWin.at(cid)) cur = aiWin.at(cid);
                else if (lastWinResult.scoreDeltas.at(aiIdx) < 0 && aiLose.at(cid)) cur = aiLose.at(cid);
            }
            return cur;
        };
        auto drawRotatedTile = [&](const Tile& t, SDL_Rect dst, bool isLatest, double angle) {
            int key = (t.suit * 100 + t.val) * 2 + (isLatest ? 1 : 0);
            SDL_Texture* tex = nullptr;
            auto it = gBakedTiles.find(key);
            if (it != gBakedTiles.end() && it->second) {
                tex = it->second;
            } else {
                // 按需懒加载单张烘焙牌面（开屏零耗时，安卓也 100% 拥有高清旋转贴图）
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 44, 60);
                if (tex) {
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(tex, SDL_ScaleModeBest);
                    SDL_SetRenderTarget(ren, tex);
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
                    SDL_RenderClear(ren);
                    drawMahjongTile(ren, fontBig, fontSmall, t, {0, 0, 44, 54}, isLatest, 0);
                    SDL_SetRenderTarget(ren, nullptr);
                    gBakedTiles[key] = tex;
                }
            }
            if (!tex) {
                drawMahjongTile(ren, fontSmall, fontSmall, t, dst, isLatest, 0);
                return;
            }
            if (angle == 90.0 || angle == 270.0) {
                SDL_Rect rDst = {dst.x + (dst.w - dst.h) / 2, dst.y + (dst.h - dst.w) / 2, dst.h, dst.w};
                SDL_RenderCopyEx(ren, tex, nullptr, &rDst, angle, nullptr, SDL_FLIP_NONE);
            } else {
                SDL_RenderCopyEx(ren, tex, nullptr, &dst, angle, nullptr, SDL_FLIP_NONE);
            }
        };

        auto drawRiver3DTile = [&](const Tile& t, float x, float y, float w, float h, double angle, bool isLatest, int seat, bool showBotWall) {
            int key = (t.suit * 100 + t.val) * 2 + (isLatest ? 1 : 0);
            SDL_Texture* tex = nullptr;
            auto it = gBakedTiles.find(key);
            if (it != gBakedTiles.end() && it->second) tex = it->second;
            else {
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 44, 60);
                if (tex) {
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(tex, SDL_ScaleModeBest);
                    SDL_SetRenderTarget(ren, tex);
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
                    SDL_RenderClear(ren);
                    drawMahjongTile(ren, fontBig, fontSmall, t, {0, 0, 44, 54}, isLatest, 0);
                    SDL_SetRenderTarget(ren, nullptr);
                    gBakedTiles[key] = tex;
                }
            }
            if (!tex) return;
            auto fillPoly4 = [&](float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, SDL_Color col) {
                SDL_Vertex v[4] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}, {{x4, y4}, col, {0, 0}}};
                int ix[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(ren, nullptr, v, 4, ix, 6);
            };

            float slope = (seat == 2) ? -0.24f : ((seat == 0) ? 0.24f : 0.0f);
            float xTL = x, yTL = y;
            float xTR = x + w, yTR = y;
            float xBR = x + w + h * slope, yBR = y + h;
            float xBL = x + h * slope, yBL = y + h;

            float dyW = 4.5f, dyG = 8.0f;
            float oxSide = (seat == 2) ? 3.5f : ((seat == 0) ? -3.5f : std::max(-2.0f, std::min(2.0f, (640.0f - (x + w * 0.5f)) / 120.0f)));

            // 1. 桌面接触投影（纯垂直正下方）
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            fillPoly4(xBL - 1.0f, yBL + dyG - 1.0f, xBR + 1.0f, yBR + dyG - 1.0f,
                      xBR + 2.0f, yBR + dyG + 3.0f, xBL - 1.0f, yBL + dyG + 3.0f, {6, 16, 10, 150});
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

            // 2. 纯垂直向下双色厚底（复刻《雀魂》：顶部无多余侧边，仅底端垂直落出象牙白+翡翠绿）
            if (showBotWall) {
                fillPoly4(xBL, yBL, xBR, yBR, xBR, yBR + dyW, xBL, yBL + dyW, {226, 222, 210, 255});
                fillPoly4(xBL, yBL + dyW, xBR, yBR + dyW, xBR, yBR + dyG, xBL, yBL + dyG, {14, 114, 58, 255});
                SDL_SetRenderDrawColor(ren, 150, 145, 134, 255);
                SDL_RenderDrawLine(ren, (int)xBL, (int)(yBL + dyW), (int)xBR, (int)(yBR + dyW));
                SDL_SetRenderDrawColor(ren, 10, 72, 38, 255);
                SDL_RenderDrawLine(ren, (int)xBL, (int)(yBL + dyG), (int)xBR, (int)(yBR + dyG));
                SDL_RenderDrawLine(ren, (int)xBL, (int)yBL, (int)xBL, (int)(yBL + dyG));
                SDL_RenderDrawLine(ren, (int)xBR, (int)yBR, (int)xBR, (int)(yBR + dyG));
            }

            // 4. 顶层斜切抛光牌面贴图（点炮牌按胡牌方专属颜色高亮烙印，普通最新牌暖黄高亮）
            SDL_Color c = isLatest ? SDL_Color{255, 248, 195, 255} : SDL_Color{255, 255, 255, 255};
            if (t.huBySeat == 3)      c = {255, 190, 190, 255}; // 被你(玩家)胡：赤金红
            else if (t.huBySeat == 0) c = {180, 230, 255, 255}; // 被下家胡：天青蓝
            else if (t.huBySeat == 1) c = {230, 195, 255, 255}; // 被对家胡：紫罗兰
            else if (t.huBySeat == 2) c = {255, 212, 165, 255}; // 被上家胡：琥珀橙
            float vMax = 52.0f / 58.0f;
            SDL_FPoint uvTL{0, 0}, uvTR{1, 0}, uvBR{1, vMax}, uvBL{0, vMax};
            if (angle == 180.0) { uvTL = {1, vMax}; uvTR = {0, vMax}; uvBR = {0, 0}; uvBL = {1, 0}; }
            else if (angle == 90.0) { uvTL = {0, vMax}; uvTR = {0, 0}; uvBR = {1, 0}; uvBL = {1, vMax}; }
            else if (angle == 270.0) { uvTL = {1, 0}; uvTR = {1, vMax}; uvBR = {0, vMax}; uvBL = {0, 0}; }
            SDL_Vertex verts[4] = {{{xTL, yTL}, c, uvTL}, {{xTR, yTR}, c, uvTR}, {{xBR, yBR}, c, uvBR}, {{xBL, yBL}, c, uvBL}};
            int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(ren, tex, verts, 4, idx, 6);

            SDL_Color bCol = isLatest ? SDL_Color{234, 179, 8, 255} : SDL_Color{58, 54, 48, 255};
            if (t.huBySeat == 3)      bCol = {220, 38, 38, 255};
            else if (t.huBySeat == 0) bCol = {2, 132, 199, 255};
            else if (t.huBySeat == 1) bCol = {147, 51, 234, 255};
            else if (t.huBySeat == 2) bCol = {234, 88, 12, 255};
            SDL_SetRenderDrawColor(ren, bCol.r, bCol.g, bCol.b, 255);
            SDL_RenderDrawLine(ren, (int)xTL, (int)yTL, (int)xTR, (int)yTR);
            SDL_RenderDrawLine(ren, (int)xTR, (int)yTR, (int)xBR, (int)yBR);
            SDL_RenderDrawLine(ren, (int)xBR, (int)yBR, (int)xBL, (int)yBL);
            SDL_RenderDrawLine(ren, (int)xBL, (int)yBL, (int)xTL, (int)yTL);
            if (t.huBySeat >= 0) {
                SDL_RenderDrawLine(ren, (int)xTL + 1, (int)yTL + 1, (int)xTR - 1, (int)yTR + 1);
                SDL_RenderDrawLine(ren, (int)xBL + 1, (int)yBL - 1, (int)xBR - 1, (int)yBR - 1);
            }
        };

        // 专用于左右两家：沿桌面斜率(-0.36111 / +0.36111)平行四边形透视 + 纯垂直向下双色厚底（零缺角）
        auto drawSlantedSideTile = [&](const Tile& t, float xTop, float yTop, float w, float h, bool isLatest, bool isLeft, bool isEndTile = true, bool isStartTile = false) {
            (void)isStartTile;
            int key = (t.suit * 100 + t.val) * 2 + (isLatest ? 1 : 0);
            SDL_Texture* tex = nullptr;
            auto it = gBakedTiles.find(key);
            if (it != gBakedTiles.end() && it->second) tex = it->second;
            else {
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 44, 60);
                if (tex) {
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(tex, SDL_ScaleModeBest);
                    SDL_SetRenderTarget(ren, tex);
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
                    SDL_RenderClear(ren);
                    drawMahjongTile(ren, fontBig, fontSmall, t, {0, 0, 44, 54}, isLatest, 0);
                    SDL_SetRenderTarget(ren, nullptr);
                    gBakedTiles[key] = tex;
                }
            }
            if (!tex) return;
            auto fillPoly4 = [&](float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, SDL_Color col) {
                SDL_Vertex v[4] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}, {{x4, y4}, col, {0, 0}}};
                int ix[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(ren, nullptr, v, 4, ix, 6);
            };
            float slope = isLeft ? -0.36111f : 0.36111f;
            float xBot = xTop + h * slope;
            float yBot = yTop + h;
            float liftY = 7.0f;
            float fyTop = yTop - liftY;
            float fyBot = yBot - liftY;
            float dyW = 4.5f, dyG = 8.0f;

            // 1. 桌面接触投影
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            fillPoly4(xTop, yTop + 1.0f, xTop + w + 2.0f, yTop + 1.0f,
                      xBot + w + 2.0f, yBot + 3.0f, xBot, yBot + 3.0f, {6, 16, 10, 150});
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

            // 2. 纯垂直向下双色厚底（仅每组最前端一张绘制，方方正正零缺角）
            if (isEndTile) {
                fillPoly4(xBot, fyBot, xBot + w, fyBot, xBot + w, fyBot + dyW, xBot, fyBot + dyW, {226, 222, 210, 255});
                fillPoly4(xBot, fyBot + dyW, xBot + w, fyBot + dyW, xBot + w, fyBot + dyG, xBot, fyBot + dyG, {14, 114, 58, 255});
                SDL_SetRenderDrawColor(ren, 150, 145, 134, 255);
                SDL_RenderDrawLine(ren, (int)xBot, (int)(fyBot + dyW), (int)(xBot + w), (int)(fyBot + dyW));
                SDL_SetRenderDrawColor(ren, 10, 72, 38, 255);
                SDL_RenderDrawLine(ren, (int)xBot, (int)(fyBot + dyG), (int)(xBot + w), (int)(fyBot + dyG));
                SDL_RenderDrawLine(ren, (int)xBot, (int)fyBot, (int)xBot, (int)(fyBot + dyG));
                SDL_RenderDrawLine(ren, (int)(xBot + w), (int)fyBot, (int)(xBot + w), (int)(fyBot + dyG));
            }

            // 3. 顶层斜切抛光牌面贴图
            SDL_Color c{255, 255, 255, 255};
            float vMax = 52.0f / 58.0f;
            SDL_FPoint uvTL = isLeft ? SDL_FPoint{0.0f, vMax} : SDL_FPoint{1.0f, 0.0f};
            SDL_FPoint uvTR = isLeft ? SDL_FPoint{0.0f, 0.0f} : SDL_FPoint{1.0f, vMax};
            SDL_FPoint uvBR = isLeft ? SDL_FPoint{1.0f, 0.0f} : SDL_FPoint{0.0f, vMax};
            SDL_FPoint uvBL = isLeft ? SDL_FPoint{1.0f, vMax} : SDL_FPoint{0.0f, 0.0f};
            SDL_Vertex verts[4] = {
                {{xTop, fyTop}, c, uvTL},
                {{xTop + w, fyTop}, c, uvTR},
                {{xBot + w, fyBot}, c, uvBR},
                {{xBot, fyBot}, c, uvBL}
            };
            int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(ren, tex, verts, 4, idx, 6);

            // 4. 顶层牌面深色清晰轮廓线
            SDL_SetRenderDrawColor(ren, isLatest ? 234 : 58, isLatest ? 179 : 54, isLatest ? 8 : 48, 255);
            SDL_RenderDrawLine(ren, (int)xTop, (int)fyTop, (int)(xTop + w), (int)fyTop);
            SDL_RenderDrawLine(ren, (int)(xTop + w), (int)fyTop, (int)(xBot + w), (int)fyBot);
            SDL_RenderDrawLine(ren, (int)(xBot + w), (int)fyBot, (int)xBot, (int)fyBot);
            SDL_RenderDrawLine(ren, (int)xBot, (int)fyBot, (int)xTop, (int)fyTop);
        };

        auto drawSlantedBackTile = [&](float xTop, float yTop, float w, float h, bool isLeft, bool isEndTile = false, bool isStartTile = false) {
            (void)isStartTile;
            auto fillPoly4 = [&](float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, SDL_Color col) {
                SDL_Vertex v[4] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}, {{x4, y4}, col, {0, 0}}};
                int ix[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(ren, nullptr, v, 4, ix, 6);
            };
            float slope = isLeft ? -0.36111f : 0.36111f;
            float xBot = xTop + h * slope;
            float yBot = yTop + h;
            float liftY = 7.0f;
            float fyTop = yTop - liftY;
            float fyBot = yBot - liftY;
            float dyG = 4.0f, dyW = 8.0f;

            // 1. 桌面接触投影
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            fillPoly4(xTop, yTop + 1.0f, xTop + w + 2.0f, yTop + 1.0f,
                      xBot + w + 2.0f, yBot + 3.0f, xBot, yBot + 3.0f, {6, 16, 10, 150});
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

            // 2. 纯垂直向下翻转厚底（上绿下白，与牌面严丝合缝）
            if (isEndTile) {
                fillPoly4(xBot, fyBot, xBot + w, fyBot, xBot + w, fyBot + dyG, xBot, fyBot + dyG, {14, 114, 58, 255});
                fillPoly4(xBot, fyBot + dyG, xBot + w, fyBot + dyG, xBot + w, fyBot + dyW, xBot, fyBot + dyW, {226, 222, 210, 255});
                SDL_SetRenderDrawColor(ren, 10, 72, 38, 255);
                SDL_RenderDrawLine(ren, (int)xBot, (int)(fyBot + dyG), (int)(xBot + w), (int)(fyBot + dyG));
                SDL_SetRenderDrawColor(ren, 150, 145, 134, 255);
                SDL_RenderDrawLine(ren, (int)xBot, (int)(fyBot + dyW), (int)(xBot + w), (int)(fyBot + dyW));
                SDL_RenderDrawLine(ren, (int)xBot, (int)fyBot, (int)xBot, (int)(fyBot + dyW));
                SDL_RenderDrawLine(ren, (int)(xBot + w), (int)fyBot, (int)(xBot + w), (int)(fyBot + dyW));
            }

            // 3. 顶面翡翠绿牌背
            fillPoly4(xTop, fyTop, xTop + w, fyTop, xBot + w, fyBot, xBot, fyBot, {20, 142, 74, 255});
            SDL_SetRenderDrawColor(ren, 85, 205, 135, 255);
            SDL_RenderDrawLine(ren, (int)(xTop + 2), (int)(fyTop + 2), (int)(xTop + w - 2), (int)(fyTop + 2));
            SDL_SetRenderDrawColor(ren, 10, 68, 36, 255);
            SDL_RenderDrawLine(ren, (int)xTop, (int)fyTop, (int)(xTop + w), (int)fyTop);
            SDL_RenderDrawLine(ren, (int)(xTop + w), (int)fyTop, (int)(xBot + w), (int)fyBot);
            SDL_RenderDrawLine(ren, (int)(xBot + w), (int)fyBot, (int)xBot, (int)fyBot);
            SDL_RenderDrawLine(ren, (int)xBot, (int)fyBot, (int)xTop, (int)fyTop);
        };

        // (对家圆形头像、手牌、摊牌与副露已移至牌桌绘制之后，确保浮在桌面上不被木沿遮挡)

        // (左右两家头像框与副露已移至牌桌绘制之后，确保浮在桌沿上方不被遮挡)
        auto drawQuad = [&](float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, SDL_Color col) {
            SDL_Vertex verts[4] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}, {{x4, y4}, col, {0, 0}}};
            int indices[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(ren, nullptr, verts, 4, indices, 6);
        };

        // 1. 外围紫檀/花梨实木桌沿（仅上、左、右三面，玩家近端直接延伸出屏幕底部 y=720，取消底部桌框）
        SDL_Color woodBase = (gThemeMode == 1) ? SDL_Color{56, 22, 16, 255} : SDL_Color{72, 42, 22, 255};
        SDL_Color woodHigh = (gThemeMode == 1) ? SDL_Color{92, 38, 26, 255} : SDL_Color{112, 68, 36, 255};
        drawQuad(210, 128, 1070, 128, 1280, 720, 0, 720, woodBase);
        drawQuad(222, 136, 1058, 136, 1264, 720, 16, 720, woodHigh);

        // 2. 加宽主桌面梯形（上宽 828px，下宽铺满 1244px 直达屏幕底端，把玩家手牌与副露全包进桌面）
        SDL_Color feltTop = (gThemeMode == 1) ? SDL_Color{24, 52, 42, 255} : SDL_Color{14, 72, 42, 255};
        SDL_Color feltBot = (gThemeMode == 1) ? SDL_Color{36, 72, 58, 255} : SDL_Color{22, 98, 58, 255};
        SDL_Vertex feltVerts[4] = {{{226, 144}, feltTop, {0, 0}}, {{1054, 144}, feltTop, {0, 0}}, {{1262, 720}, feltBot, {0, 0}}, {{18, 720}, feltBot, {0, 0}}};
        int feltIdx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(ren, nullptr, feltVerts, 4, feltIdx, 6);

        // 3. 程序化木纹年轮与温润漆面光泽 + 三面鎏金双嵌丝线（底边彻底敞开）
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        for (int wy = 148; wy < 718; wy += 8) {
            float prog = (wy - 144.0f) / 576.0f;
            int lx = (int)(226.0f - prog * 208.0f) + 6;
            int rx = (int)(1054.0f + prog * 208.0f) - 6;
            SDL_SetRenderDrawColor(ren, 12, 28, 20, (wy % 16 == 0) ? 28 : 16);
            int prevX = lx, prevY = wy;
            for (int s = 1; s <= 14; ++s) {
                float u = (float)s / 14.0f;
                int curX = lx + (int)((rx - lx) * u);
                int curY = wy + (int)(std::sin(u * 8.5f + wy * 0.04f) * 2.2f);
                SDL_RenderDrawLine(ren, prevX, prevY, curX, curY);
                prevX = curX; prevY = curY;
            }
        }
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

        SDL_SetRenderDrawColor(ren, 234, 179, 8, 230);
        SDL_RenderDrawLine(ren, 226, 144, 1054, 144);
        SDL_RenderDrawLine(ren, 1054, 144, 1262, 720);
        SDL_RenderDrawLine(ren, 226, 144, 18, 720);
        SDL_SetRenderDrawColor(ren, 217, 155, 38, 120);
        SDL_RenderDrawLine(ren, 232, 149, 1048, 149);
        SDL_RenderDrawLine(ren, 1048, 149, 1254, 720);
        SDL_RenderDrawLine(ren, 232, 149, 26, 720);

        // 4. 2.5D 俯视透视中央罗盘（精巧缩小 + 东西贴边斜框）
        int compassCx = 640, compassCy = 348;
        {
            auto drawAALine = [&](float x1, float y1, float x2, float y2, float thickness, SDL_Color col) {
                float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.5f) return;
                float nx = -dy / len, ny = dx / len, hw = thickness * 0.5f, feather = 0.85f;
                SDL_Color cIn{col.r, col.g, col.b, col.a}, cOut{col.r, col.g, col.b, 0};
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_Vertex vCore[4] = {{{x1+nx*hw,y1+ny*hw},cIn,{0,0}},{{x2+nx*hw,y2+ny*hw},cIn,{0,0}},{{x2-nx*hw,y2-ny*hw},cIn,{0,0}},{{x1-nx*hw,y1-ny*hw},cIn,{0,0}}};
                SDL_Vertex vL[4] = {{{x1+nx*(hw+feather),y1+ny*(hw+feather)},cOut,{0,0}},{{x2+nx*(hw+feather),y2+ny*(hw+feather)},cOut,{0,0}},{{x2+nx*hw,y2+ny*hw},cIn,{0,0}},{{x1+nx*hw,y1+ny*hw},cIn,{0,0}}};
                SDL_Vertex vR[4] = {{{x1-nx*hw,y1-ny*hw},cIn,{0,0}},{{x2-nx*hw,y2-ny*hw},cIn,{0,0}},{{x2-nx*(hw+feather),y2-ny*(hw+feather)},cOut,{0,0}},{{x1-nx*(hw+feather),y1-ny*(hw+feather)},cOut,{0,0}}};
                int ix[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(ren, nullptr, vCore, 4, ix, 6);
                SDL_RenderGeometry(ren, nullptr, vL, 4, ix, 6);
                SDL_RenderGeometry(ren, nullptr, vR, 4, ix, 6);
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            };
            auto projC = [&](float dx, float dy) -> SDL_FPoint { return {compassCx + dx * (1.0f + (dy / 90.0f) * 0.13f), compassCy + dy * 0.60f}; };
            float rOut = 78.0f, rIn = 69.0f;
            for (int i = 0; i < 8; ++i) {
                float a1 = (i * 45.0f + 22.5f) * 3.14159f / 180.0f, a2 = ((i + 1) * 45.0f + 22.5f) * 3.14159f / 180.0f;
                SDL_FPoint p1O = projC(std::cos(a1)*rOut, std::sin(a1)*rOut), p2O = projC(std::cos(a2)*rOut, std::sin(a2)*rOut);
                SDL_FPoint p1I = projC(std::cos(a1)*rIn,  std::sin(a1)*rIn),  p2I = projC(std::cos(a2)*rIn,  std::sin(a2)*rIn);
                drawQuad(p1O.x, p1O.y, p2O.x, p2O.y, p2O.x, p2O.y+3, p1O.x, p1O.y+3, {24,10,8,255});
                drawQuad(compassCx, compassCy, p1O.x, p1O.y, p2O.x, p2O.y, compassCx, compassCy, {48,20,16,255});
                drawQuad(compassCx, compassCy, p1I.x, p1I.y, p2I.x, p2I.y, compassCx, compassCy, {22,46,36,255});
                drawAALine(p1O.x, p1O.y, p2O.x, p2O.y, 1.4f, {234, 179, 8, 255});
                drawAALine(p1I.x, p1I.y, p2I.x, p2I.y, 1.1f, {234, 179, 8, 240});
            }
            for (int k = 0; k < 36; ++k) {
                float ang = k * 10.0f * 3.14159f / 180.0f; bool mj = (k % 3 == 0);
                SDL_FPoint ps = projC(std::cos(ang)*(mj?61:64), std::sin(ang)*(mj?61:64)), pe = projC(std::cos(ang)*68, std::sin(ang)*68);
                drawAALine(ps.x, ps.y, pe.x, pe.y, mj ? 1.2f : 0.8f, mj ? SDL_Color{254,240,138,255} : SDL_Color{217,155,38,230});
            }
            std::vector<std::string> wCh = {"东", "南", "西", "北"};
            for (int s = 0; s < 4; ++s) {
                int wIdx = (dealerSeat - s + 4) % 4; bool act = (turn == s);
                SDL_Color bgC = act ? SDL_Color{185,28,28,245} : SDL_Color{28,20,18,245}, bdC = act ? SDL_Color{254,240,138,255} : SDL_Color{217,155,38,255};
                SDL_Color wCol = act ? SDL_Color{254,240,138,255} : ((wIdx==0)?SDL_Color{248,113,113,255}:SDL_Color{234,179,8,255});
                SDL_Rect wb = (s==0) ? SDL_Rect{compassCx+39,compassCy-9,18,18} : ((s==1) ? SDL_Rect{compassCx-9,compassCy-37,18,15} : ((s==2) ? SDL_Rect{compassCx-57,compassCy-9,18,18} : SDL_Rect{compassCx-9,compassCy+22,18,16}));
                SDL_SetRenderDrawColor(ren,bgC.r,bgC.g,bgC.b,245); SDL_RenderFillRect(ren,&wb);
                SDL_SetRenderDrawColor(ren,bdC.r,bdC.g,bdC.b,255); SDL_RenderDrawRect(ren,&wb);
                TTF_Font* wf = fontTag ? fontTag : fontSmall;
                int ww = 0, wh = 0; TTF_SizeUTF8(wf, wCh[wIdx].c_str(), &ww, &wh); ww /= 2; wh /= 2;
                drawText(ren, wf, wCh[wIdx], wb.x + (wb.w - ww) / 2 - 1, wb.y + (wb.h - wh) / 2 - 1, wCol);
            }
        }
        // 5. 动态四面双层 3D 牌山（掷骰子时模拟自动麻将机一墩墩码起，开局后按庄家与骰子开门逐墩减少）
        {
            int perSide = 17;
            int totalStacks = 68;
            bool stackPresent[68][2];
            for (int i = 0; i < totalStacks; ++i) { stackPresent[i][0] = false; stackPresent[i][1] = false; }

            if (phase == 5) {
                Uint32 el = SDL_GetTicks() - diceAnimStart;
                if (el < 1400) {
                    // 阶段1：四面牌山顺时针一墩墩升起码齐
                    int builtStacks = std::min(totalStacks, (int)(el * totalStacks / 1400));
                    int startSide = (dealerSeat + 1) % 4;
                    for (int k = 0; k < builtStacks; ++k) {
                        int idx = (startSide * perSide + k) % totalStacks;
                        stackPresent[idx][0] = true;
                        stackPresent[idx][1] = true;
                    }
                } else {
                    // 阶段2：四家四张四张抓牌，牌山同步从开门处一轮轮减少并伴随抓牌音效
                    static int lastDealStep = -1;
                    int dealStep = (int)((el - 1400) / 220) + 1;
                    if (dealStep != lastDealStep && dealStep <= 4) {
                        lastDealStep = dealStep;
                        playSfx(gSfxPlay);
                    }
                    int takenTiles = std::min(52, dealStep * 16);
                    int remDealTiles = totalStacks * 2 - takenTiles;
                    int seatToWallSide[4] = {1, 2, 3, 0};
                    int dealerWallSide = seatToWallSide[std::max(0, std::min(3, dealerSeat))];
                    int diceVal = std::max(2, std::min(12, dice1 + dice2));
                    int openSide = (dealerWallSide + (diceVal - 1)) % 4;
                    int deadEndIdx = (openSide * perSide + std::min(perSide - 1, diceVal)) % totalStacks;
                    for (int t = 0; t < remDealTiles; ++t) {
                        int idx = (deadEndIdx - 1 - (t / 2) + totalStacks * 4) % totalStacks;
                        stackPresent[idx][t % 2] = true;
                    }
                }
            } else {
                int seatToWallSide[4] = {1, 2, 3, 0};
                int dealerWallSide = seatToWallSide[std::max(0, std::min(3, dealerSeat))];
                int diceVal = std::max(2, std::min(12, dice1 + dice2));
                int openSide = (dealerWallSide + (diceVal - 1)) % 4;
                int deadEndIdx = (openSide * perSide + std::min(perSide - 1, diceVal)) % totalStacks;

                int remTiles = (int)wall.size();
                for (int t = 0; t < remTiles && t < totalStacks * 2; ++t) {
                    int stackOffset = t / 2;
                    int layer = (t % 2 == 0) ? 0 : 1;
                    int idx = (deadEndIdx - 1 - stackOffset + totalStacks * 4) % totalStacks;
                    stackPresent[idx][layer] = true;
                }
            }

            auto drawRealisticStack = [&](int x, int y, int w, int h, bool hasBot, bool hasTop, bool horiz) {
                if (!hasBot && !hasTop) return;
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_Rect sh = {x + 2, y + 6, w, h};
                SDL_SetRenderDrawColor(ren, 6, 18, 12, 140); SDL_RenderFillRect(ren, &sh);
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

                if (hasBot) {
                    SDL_Rect bBone = {x, y + 4, w, h};
                    SDL_SetRenderDrawColor(ren, 226, 220, 204, 255); SDL_RenderFillRect(ren, &bBone);
                    SDL_Rect bJade = horiz ? SDL_Rect{x, y + 4, w, h - 3} : SDL_Rect{x + 2, y + 4, w - 4, h - 2};
                    SDL_SetRenderDrawColor(ren, 15, 108, 58, 255); SDL_RenderFillRect(ren, &bJade);
                    SDL_SetRenderDrawColor(ren, 12, 70, 38, 255); SDL_RenderDrawRect(ren, &bBone);
                }
                if (hasTop) {
                    SDL_Rect tBone = {x, y, w, h};
                    SDL_SetRenderDrawColor(ren, 244, 240, 228, 255); SDL_RenderFillRect(ren, &tBone);
                    SDL_Rect tJade = horiz ? SDL_Rect{x + 1, y, w - 2, h - 4} : SDL_Rect{x + 2, y, w - 4, h - 3};
                    SDL_SetRenderDrawColor(ren, 22, 148, 80, 255); SDL_RenderFillRect(ren, &tJade);
                    SDL_SetRenderDrawColor(ren, 90, 210, 140, 255);
                    SDL_RenderDrawLine(ren, tJade.x + 1, tJade.y + 1, tJade.x + tJade.w - 2, tJade.y + 1);
                    SDL_SetRenderDrawColor(ren, 14, 88, 48, 255); SDL_RenderDrawRect(ren, &tBone);
                }
            };

            for (int k = 0; k < perSide; ++k) {
                int idx = 0 * perSide + k;
                int xP = 640 + (perSide * 20) / 2 - (k + 1) * 20;
                drawRealisticStack(xP, 512, 19, 25, stackPresent[idx][0], stackPresent[idx][1], true);
            }
            for (int k = 0; k < perSide; ++k) {
                int idx = 1 * perSide + k;
                int yP = 338 + (perSide * 14) / 2 - (k + 1) * 14;
                int xP = 965 + (perSide - 1 - k) * 2;
                drawRealisticStack(xP, yP, 25, 13, stackPresent[idx][0], stackPresent[idx][1], false);
            }
            for (int k = 0; k < perSide; ++k) {
                int idx = 2 * perSide + k;
                int xP = 640 - (perSide * 18) / 2 + k * 18;
                drawRealisticStack(xP, 194, 17, 23, stackPresent[idx][0], stackPresent[idx][1], true);
            }
            for (int k = 0; k < perSide; ++k) {
                int idx = 3 * perSide + k;
                int yP = 338 - (perSide * 14) / 2 + k * 14;
                int xP = 290 - k * 2;
                drawRealisticStack(xP, yP, 25, 13, stackPresent[idx][0], stackPresent[idx][1], false);
            }
        }

        // 6. 公共工具：圆形金框头像 & 侧边悬浮圆角吐槽气泡
        auto drawRoundAvatar = [&](int cx, int cy, int rad, SDL_Texture* tex) {
            drawCircle(ren, cx, cy + 3, rad + 4, {12, 18, 16, 255});
            drawCircle(ren, cx, cy, rad + 3, {234, 179, 8, 255});
            drawCircle(ren, cx, cy, rad, {28, 36, 32, 255});
            if (tex) {
                int imgSz = (int)(rad * 1.44f);
                SDL_Rect dst = {cx - imgSz / 2, cy - imgSz / 2, imgSz, imgSz};
                SDL_RenderCopy(ren, tex, nullptr, &dst);
            }
        };
        auto drawSideBubble = [&](SDL_Rect b, const std::string& msg, bool pointLeft) {
            int r = 16;
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 254, 243, 175, 245);
            SDL_Rect bodyH = {b.x + r, b.y, b.w - 2 * r, b.h};
            SDL_Rect bodyV = {b.x, b.y + r, b.w, b.h - 2 * r};
            SDL_RenderFillRect(ren, &bodyH);
            SDL_RenderFillRect(ren, &bodyV);
            drawCircle(ren, b.x + r, b.y + r, r, {254, 243, 175, 255});
            drawCircle(ren, b.x + b.w - r, b.y + r, r, {254, 243, 175, 255});
            drawCircle(ren, b.x + r, b.y + b.h - r, r, {254, 243, 175, 255});
            drawCircle(ren, b.x + b.w - r, b.y + b.h - r, r, {254, 243, 175, 255});
            // 金色边框描边
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderDrawLine(ren, b.x + r, b.y, b.x + b.w - r, b.y);
            SDL_RenderDrawLine(ren, b.x + r, b.y + b.h, b.x + b.w - r, b.y + b.h);
            SDL_RenderDrawLine(ren, b.x, b.y + r, b.x, b.y + b.h - r);
            SDL_RenderDrawLine(ren, b.x + b.w, b.y + r, b.x + b.w, b.y + b.h - r);
            // 四个圆角弧边精细描边
            // (简化为圆角或直接靠矩形与三角补全)
            int py = b.y + 22;
            if (pointLeft) {
                drawQuad(b.x - 10, py, b.x + 2, py - 7, b.x + 2, py + 7, b.x - 10, py, {217, 155, 38, 255});
                drawQuad(b.x - 9, py, b.x + 2, py - 6, b.x + 2, py + 6, b.x - 9, py, {254, 243, 175, 255});
            } else {
                drawQuad(b.x + b.w + 10, py, b.x + b.w - 2, py - 7, b.x + b.w - 2, py + 7, b.x + b.w + 10, py, {217, 155, 38, 255});
                drawQuad(b.x + b.w + 9, py, b.x + b.w - 2, py - 6, b.x + b.w - 2, py + 6, b.x + b.w + 9, py, {254, 243, 175, 255});
            }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            drawTextWrapped(ren, fontSmall, msg, b.x + 10, b.y + 8, b.w - 20, cDark);
        };

        // 7. 对家（上方，座位 1）：圆形金框头像 + 信息条 + 右侧悬浮气泡 + 真实3D手牌/桌面上摊牌
        {
            drawRoundAvatar(432, 74, 34, getAiAvatar(1));
            SDL_Rect topPill = {472, 42, 168, 64};
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 28, 16, 22, 225); SDL_RenderFillRect(ren, &topPill);
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 225); SDL_RenderDrawRect(ren, &topPill);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            drawText(ren, fontSmall, ais.at(1).name, topPill.x + 8, topPill.y + 6, cWhite);
            drawText(ren, fontSmall, "点:" + std::to_string(ais.at(1).score) + " | " + std::to_string(ais.at(1).hand.size()) + "张", topPill.x + 8, topPill.y + 34, cGold);

            SDL_Rect tagTop = {dealerSeat == 1 ? 437 : 408, 102, 48, 20};
            SDL_SetRenderDrawColor(ren, 146, 64, 14, 245); SDL_RenderFillRect(ren, &tagTop);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &tagTop);
            drawText(ren, fontTag ? fontTag : fontSmall, "对家", tagTop.x + 9, tagTop.y + 1, cYellow);
            drawSideBubble({652, 42, 228, 64}, ais.at(1).bubble, true);

            int cnt = (int)ais.at(1).hand.size();
            if (phase == 5) {
                Uint32 el = SDL_GetTicks() - diceAnimStart;
                cnt = (el < 1400) ? 0 : std::min(cnt, ((int)((el - 1400) / 220) + 1) * 4);
            }
            int tw = (phase == 3) ? 35 : 24, th = (phase == 3) ? 49 : 36;
            int startX = 640 - (cnt * (tw + 1)) / 2 - (ais.at(1).melds.empty() ? 0 : 48);
            for (int k = 0; k < cnt; ++k) {
                if (phase == 3) {
                    float hx = (float)(startX + (cnt - 1 - k) * (tw + 1));
                    bool isWinCard = (lastWinResult.winnerSeat == 1 && k == cnt - 1);
                    drawRiver3DTile(ais.at(1).hand.at(k), hx, 136.0f, (float)tw, (float)(th - 4), 180.0, isWinCard, 1, true);
                } else {
                    float tx = (float)(startX + k * (tw + 1)), ty = 140.0f;
                    float w = (float)tw;
                    // 根据距离中心 640 的偏移计算向灭点收敛的棱形斜切量
                    float skewL = (640.0f - tx) * 0.035f;
                    float skewR = (640.0f - (tx + w)) * 0.035f;
                    float topH  = 10.0f;
                    float backH = 31.0f;

                    // 1. 桌面接触投影
                    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                    drawQuad(tx + 1, ty + topH + backH, tx + w + 2, ty + topH + backH,
                             tx + w + 2, ty + topH + backH + 6, tx + 1, ty + topH + backH + 6, {6, 16, 12, 175});
                    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

                    // 2. 顶部象牙白棱形/梯形牌顶（向灭点自然斜切收敛）
                    drawQuad(tx + skewL, ty, tx + w + skewR, ty,
                             tx + w, ty + topH, tx, ty + topH, {248, 246, 236, 255});
                    SDL_SetRenderDrawColor(ren, 165, 158, 142, 255);
                    SDL_RenderDrawLine(ren, (int)(tx + skewL), (int)ty, (int)(tx + w + skewR), (int)ty);
                    SDL_RenderDrawLine(ren, (int)(tx + skewL), (int)ty, (int)tx, (int)(ty + topH));
                    SDL_RenderDrawLine(ren, (int)(tx + w + skewR), (int)ty, (int)(tx + w), (int)(ty + topH));

                    // 3. 正面朝向玩家的翠绿玉背立面
                    SDL_Rect frontJade = {(int)tx, (int)(ty + topH), (int)w, (int)backH};
                    SDL_SetRenderDrawColor(ren, 18, 138, 72, 255); SDL_RenderFillRect(ren, &frontJade);
                    SDL_SetRenderDrawColor(ren, 85, 205, 135, 255);
                    SDL_RenderDrawLine(ren, frontJade.x + 1, frontJade.y + 1, frontJade.x + frontJade.w - 2, frontJade.y + 1);
                    SDL_SetRenderDrawColor(ren, 10, 68, 36, 255); SDL_RenderDrawRect(ren, &frontJade);
                }
            }
            int mx = 810, my = 148;
            for (size_t idx = 0; idx < ais.at(1).melds.size(); ++idx) {
                const auto& m = ais.at(1).melds.at(idx);
                int ox = mx + (idx % 2) * 98;
                int oy = my + (idx / 2) * 38;
                for (size_t k = 0; k < m.tiles.size(); ++k) {
                    SDL_Rect mr = {ox + (int)k * 23, oy, 22, 34};
                    if (m.type == 3 && (k == 0 || k == 3)) drawTileBack3D(ren, mr, 0);
                    else drawRiver3DTile(m.tiles.at(k), (float)mr.x, (float)mr.y, (float)mr.w, (float)(mr.h - 3), 180.0, false, 1, true);
                }
            }
        }

        // 8. 左侧上家（座位 2）：左上角独立气泡(零遮挡) + 圆形头像 + 上家徽章 + 挺拔竖立3D牌墙
        {
            // 气泡放在左上桌外空白区
            SDL_Rect b = {8, 66, 206, 62}; int r = 16;
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 254, 243, 175, 245);
            SDL_Rect r1 = {b.x+r, b.y, b.w-2*r, b.h}, r2 = {b.x, b.y+r, b.w, b.h-2*r};
            SDL_RenderFillRect(ren, &r1); SDL_RenderFillRect(ren, &r2);
            drawCircle(ren, b.x+r, b.y+r, r, {254,243,175,255}); drawCircle(ren, b.x+b.w-r, b.y+r, r, {254,243,175,255});
            drawCircle(ren, b.x+r, b.y+b.h-r, r, {254,243,175,255}); drawCircle(ren, b.x+b.w-r, b.y+b.h-r, r, {254,243,175,255});
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderDrawLine(ren, b.x+r, b.y, b.x+b.w-r, b.y); SDL_RenderDrawLine(ren, b.x+r, b.y+b.h, b.x+b.w-r, b.y+b.h);
            SDL_RenderDrawLine(ren, b.x, b.y+r, b.x, b.y+b.h-r); SDL_RenderDrawLine(ren, b.x+b.w, b.y+r, b.x+b.w, b.y+b.h-r);
            for (int dy=0; dy<=8; ++dy) { int w=8-dy; SDL_SetRenderDrawColor(ren,254,243,175,255); SDL_RenderDrawLine(ren,78-w,128+dy,78+w,128+dy); }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            drawTextWrapped(ren, fontSmall, ais.at(2).bubble, b.x+10, b.y+8, b.w-20, cDark);

            drawRoundAvatar(78, 184, 42, getAiAvatar(2));
            SDL_Rect tagLeft = {dealerSeat == 2 ? 25 : 54, 220, 48, 20};
            SDL_SetRenderDrawColor(ren, 146, 64, 14, 245); SDL_RenderFillRect(ren, &tagLeft);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &tagLeft);
            drawText(ren, fontTag ? fontTag : fontSmall, "上家", tagLeft.x + 9, tagLeft.y + 1, cYellow);

            SDL_Rect infoPill = {4, 244, 168, 76};
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 28, 16, 22, 225); SDL_RenderFillRect(ren, &infoPill);
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 225); SDL_RenderDrawRect(ren, &infoPill);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            int nw = 0, nh = 0; TTF_SizeUTF8(fontSmall, ais.at(2).name.c_str(), &nw, &nh); nw /= 2; nh /= 2;
            drawText(ren, fontSmall, ais.at(2).name, infoPill.x + std::max(4, (infoPill.w - nw) / 2), infoPill.y + 4, cWhite);
            drawText(ren, fontSmall, "点:" + std::to_string(ais.at(2).score), infoPill.x + 22, infoPill.y + 26, cGold);
            drawText(ren, fontSmall, "手牌:" + std::to_string(ais.at(2).hand.size()) + "张", infoPill.x + 28, infoPill.y + 46, cCyan);

            int cnt = (int)ais.at(2).hand.size();
            if (phase == 5) {
                Uint32 el = SDL_GetTicks() - diceAnimStart;
                cnt = (el < 1400) ? 0 : std::min(cnt, ((int)((el - 1400) / 220) + 1) * 4);
            }
            float curLeftY = 178.0f;
            for (size_t idx = 0; idx < ais.at(2).melds.size(); ++idx) {
                const auto& m = ais.at(2).melds.at(idx);
                for (size_t k = 0; k < m.tiles.size(); ++k) {
                    float ty = curLeftY + k * 17.5f;
                    float tx = 260.0f - (ty - 144.0f) * 0.36111f;
                    if (m.type == 3 && (k == 0 || k == 3)) drawSlantedBackTile(tx, ty, 36.0f, 18.0f, true, k + 1 == m.tiles.size(), k == 0);
                    else drawSlantedSideTile(m.tiles.at(k), tx, ty, 36.0f, 18.0f, false, true, k + 1 == m.tiles.size(), k == 0);
                }
                curLeftY += m.tiles.size() * 19.0f + 5.0f;
            }
            if (phase == 3) {
                float startY = ais.at(2).melds.empty() ? 215.0f : (curLeftY + 4.0f);
                float maxSpan = std::max(60.0f, 488.0f - startY);
                float stepY = std::min(20.5f, maxSpan / std::max(1, cnt));
                for (int k = 0; k < cnt; ++k) {
                    float py = startY + k * stepY;
                    float px = 260.0f - (py - 144.0f) * 0.36111f;
                    bool isWinCard = (lastWinResult.winnerSeat == 2 && k == cnt - 1);
                    drawSlantedSideTile(ais.at(2).hand.at(k), px, py, 46.0f, std::min(25.0f, stepY - 1.5f), isWinCard, true);
                }
            } else {
                float leftHandCenterY = ais.at(2).melds.empty() ? 355.0f : std::max(375.0f, curLeftY + cnt * 8.8f + 12.0f);
                float stepY = 17.5f, startY = leftHandCenterY - (cnt * stepY) * 0.5f;
                for (int k = 0; k < cnt; ++k) {
                    float y1 = startY + k * stepY, y2 = y1 + stepY - 2.0f;
                    float t1 = (y1 - 144.0f) / 576.0f, t2 = (y2 - 144.0f) / 576.0f;
                    float xOut1 = 264.0f - 208.0f * t1, xOut2 = 264.0f - 208.0f * t2;
                    float whiteW = 10.5f + 1.5f * t1, greenW = 5.5f + 1.2f * t1, hLift = 27.0f;
                    // 桌面投影（严格水平底边）
                    drawQuad(xOut1 + 2, y1 + 2, xOut1 + whiteW + greenW + 4, y1 + 2,
                             xOut2 + whiteW + greenW + 4, y2 + 2, xOut2 + 2, y2 + 2, {6, 18, 12, 165});
                    // 顶面：外侧象牙白牌面(朝向AI) + 内侧翡翠绿牌背(朝向牌河)
                    drawQuad(xOut1, y1 - hLift, xOut1 + whiteW, y1 - hLift,
                             xOut2 + whiteW, y2 - hLift, xOut2, y2 - hLift, {246, 244, 236, 255});
                    drawQuad(xOut1 + whiteW, y1 - hLift, xOut1 + whiteW + greenW, y1 - hLift,
                             xOut2 + whiteW + greenW, y2 - hLift, xOut2 + whiteW, y2 - hLift, {18, 138, 72, 255});
                    // 水平分界线与外框线
                    SDL_SetRenderDrawColor(ren, 155, 150, 138, 255);
                    SDL_RenderDrawLine(ren, (int)xOut1, (int)(y1 - hLift), (int)(xOut1 + whiteW), (int)(y1 - hLift));
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW), (int)(y1 - hLift), (int)(xOut2 + whiteW), (int)(y2 - hLift));
                    SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW), (int)(y1 - hLift), (int)(xOut1 + whiteW + greenW), (int)(y1 - hLift));
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW + greenW), (int)(y1 - hLift), (int)(xOut1 + whiteW + greenW), (int)y1);
                    SDL_RenderDrawLine(ren, (int)(xOut2 + whiteW + greenW), (int)(y2 - hLift), (int)(xOut2 + whiteW + greenW), (int)y2);
                    // 内侧翠绿垂直立壁（严格垂直落地，笔直一面绿墙）
                    drawQuad(xOut1 + whiteW + greenW, y1 - hLift, xOut1 + whiteW + greenW, y1,
                             xOut2 + whiteW + greenW, y2, xOut2 + whiteW + greenW, y2 - hLift, {15, 118, 62, 255});
                    SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW + greenW), (int)(y1 - hLift), (int)(xOut2 + whiteW + greenW), (int)(y2 - hLift));
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW + greenW), (int)y1, (int)(xOut2 + whiteW + greenW), (int)y2);
                    // 最前端一张牌的垂直直角端面（外白内绿，标准长方体端面）
                    int lyTop = (int)std::round(y1 - hLift), lyBot = (int)std::round(y2 - hLift);
                    SDL_SetRenderDrawColor(ren, 120, 115, 104, 255);
                    SDL_RenderDrawLine(ren, (int)xOut1, lyTop, (int)(xOut1 + whiteW), lyTop);
                    SDL_RenderDrawLine(ren, (int)xOut2, lyBot, (int)(xOut2 + whiteW), lyBot);
                    SDL_SetRenderDrawColor(ren, 8, 56, 30, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 + whiteW), lyTop, (int)(xOut1 + whiteW + greenW), lyTop);
                    SDL_RenderDrawLine(ren, (int)(xOut2 + whiteW), lyBot, (int)(xOut2 + whiteW + greenW), lyBot);
                    SDL_RenderDrawLine(ren, (int)(xOut2 + whiteW + greenW), lyBot, (int)(xOut2 + whiteW + greenW), (int)std::round(y2));
                    if (k == cnt - 1) {
                        drawQuad(xOut2, y2 - hLift, xOut2 + whiteW, y2 - hLift,
                                 xOut2 + whiteW, y2, xOut2, y2, {216, 210, 194, 255});
                        drawQuad(xOut2 + whiteW, y2 - hLift, xOut2 + whiteW + greenW, y2 - hLift,
                                 xOut2 + whiteW + greenW, y2, xOut2 + whiteW, y2, {13, 102, 54, 255});
                        SDL_SetRenderDrawColor(ren, 145, 140, 128, 255);
                        SDL_RenderDrawLine(ren, (int)(xOut2 + whiteW), (int)(y2 - hLift), (int)(xOut2 + whiteW), (int)y2);
                        SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                        SDL_RenderDrawLine(ren, (int)xOut2, (int)y2, (int)(xOut2 + whiteW + greenW), (int)y2);
                        SDL_RenderDrawLine(ren, (int)(xOut2 + whiteW + greenW), (int)(y2 - hLift), (int)(xOut2 + whiteW + greenW), (int)y2);
                        SDL_RenderDrawLine(ren, (int)xOut2, (int)(y2 - hLift), (int)xOut2, (int)y2);
                    }
                }
            }
        }

        // 9. 右侧下家（座位 0）：右上角独立气泡(零遮挡) + 圆形头像 + 下家徽章 + 挺拔竖立3D牌墙
        {
            // 气泡放在右上桌外空白区
            SDL_Rect b = {1066, 66, 206, 62}; int r = 16;
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 254, 243, 175, 245);
            SDL_Rect r1 = {b.x+r, b.y, b.w-2*r, b.h}, r2 = {b.x, b.y+r, b.w, b.h-2*r};
            SDL_RenderFillRect(ren, &r1); SDL_RenderFillRect(ren, &r2);
            drawCircle(ren, b.x+r, b.y+r, r, {254,243,175,255}); drawCircle(ren, b.x+b.w-r, b.y+r, r, {254,243,175,255});
            drawCircle(ren, b.x+r, b.y+b.h-r, r, {254,243,175,255}); drawCircle(ren, b.x+b.w-r, b.y+b.h-r, r, {254,243,175,255});
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 255);
            SDL_RenderDrawLine(ren, b.x+r, b.y, b.x+b.w-r, b.y); SDL_RenderDrawLine(ren, b.x+r, b.y+b.h, b.x+b.w-r, b.y+b.h);
            SDL_RenderDrawLine(ren, b.x, b.y+r, b.x, b.y+b.h-r); SDL_RenderDrawLine(ren, b.x+b.w, b.y+r, b.x+b.w, b.y+b.h-r);
            for (int dy=0; dy<=8; ++dy) { int w=8-dy; SDL_SetRenderDrawColor(ren,254,243,175,255); SDL_RenderDrawLine(ren,1202-w,128+dy,1202+w,128+dy); }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            drawTextWrapped(ren, fontSmall, ais.at(0).bubble, b.x+10, b.y+8, b.w-20, cDark);

            drawRoundAvatar(1202, 184, 42, getAiAvatar(0));
            SDL_Rect tagRight = {dealerSeat == 0 ? 1149 : 1178, 220, 48, 20};
            SDL_SetRenderDrawColor(ren, 146, 64, 14, 245); SDL_RenderFillRect(ren, &tagRight);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &tagRight);
            drawText(ren, fontTag ? fontTag : fontSmall, "下家", tagRight.x + 9, tagRight.y + 1, cYellow);

            SDL_Rect infoPill = {1100, 244, 174, 76};
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 28, 16, 22, 225); SDL_RenderFillRect(ren, &infoPill);
            SDL_SetRenderDrawColor(ren, 217, 155, 38, 225); SDL_RenderDrawRect(ren, &infoPill);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            int nw = 0, nh = 0; TTF_SizeUTF8(fontSmall, ais.at(0).name.c_str(), &nw, &nh); nw /= 2; nh /= 2;
            drawText(ren, fontSmall, ais.at(0).name, infoPill.x + std::max(4, (infoPill.w - nw) / 2), infoPill.y + 4, cWhite);
            drawText(ren, fontSmall, "点:" + std::to_string(ais.at(0).score), infoPill.x + 22, infoPill.y + 26, cGold);
            drawText(ren, fontSmall, "手牌:" + std::to_string(ais.at(0).hand.size()) + "张", infoPill.x + 28, infoPill.y + 46, cCyan);

            int cnt = (int)ais.at(0).hand.size();
            if (phase == 5) {
                Uint32 el = SDL_GetTicks() - diceAnimStart;
                cnt = (el < 1400) ? 0 : std::min(cnt, ((int)((el - 1400) / 220) + 1) * 4);
            }
            float rightMeldTotalH = 0.0f;
            for (const auto& m : ais.at(0).melds) rightMeldTotalH += m.tiles.size() * 23.0f + 8.0f;
            float rightMeldStartY = 542.0f - rightMeldTotalH;

            if (phase == 3) {
                float startY = 228.0f;
                float maxSpan = std::max(80.0f, (ais.at(0).melds.empty() ? 540.0f : (rightMeldStartY - 10.0f)) - startY);
                float stepY = std::min(20.5f, maxSpan / std::max(1, cnt));
                for (int k = 0; k < cnt; ++k) {
                    float py = startY + k * stepY;
                    float px = 978.0f + (py - 144.0f) * 0.36111f;
                    bool isWinCard = (lastWinResult.winnerSeat == 0 && k == 0);
                    drawSlantedSideTile(ais.at(0).hand.at(k), px, py, 46.0f, std::min(25.0f, stepY - 1.5f), isWinCard, false);
                }
            } else {
                float rightHandCenterY = ais.at(0).melds.empty() ? 335.0f : std::min(315.0f, rightMeldStartY - cnt * 8.8f - 12.0f);
                float stepY = 17.5f, startY = rightHandCenterY - (cnt * stepY) * 0.5f;
                for (int k = 0; k < cnt; ++k) {
                    float y1 = startY + k * stepY, y2 = y1 + stepY - 2.0f;
                    float t1 = (y1 - 144.0f) / 576.0f, t2 = (y2 - 144.0f) / 576.0f;
                    float xOut1 = 1016.0f + 208.0f * t1, xOut2 = 1016.0f + 208.0f * t2;
                    float whiteW = 10.5f + 1.5f * t1, greenW = 5.5f + 1.2f * t1, hLift = 27.0f;
                    // 桌面投影（严格水平底边）
                    drawQuad(xOut1 - whiteW - greenW - 4, y1 + 2, xOut1 - 2, y1 + 2,
                             xOut2 - 2, y2 + 2, xOut2 - whiteW - greenW - 4, y2 + 2, {6, 18, 12, 165});
                    // 顶面：内侧翡翠绿牌背(朝向牌河) + 外侧象牙白牌面(朝向AI)
                    drawQuad(xOut1 - whiteW - greenW, y1 - hLift, xOut1 - whiteW, y1 - hLift,
                             xOut2 - whiteW, y2 - hLift, xOut2 - whiteW - greenW, y2 - hLift, {18, 138, 72, 255});
                    drawQuad(xOut1 - whiteW, y1 - hLift, xOut1, y1 - hLift,
                             xOut2, y2 - hLift, xOut2 - whiteW, y2 - hLift, {246, 244, 236, 255});
                    // 水平分界线与外框线
                    SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW - greenW), (int)(y1 - hLift), (int)(xOut1 - whiteW), (int)(y1 - hLift));
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW - greenW), (int)(y1 - hLift), (int)(xOut1 - whiteW - greenW), (int)y1);
                    SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW - greenW), (int)(y2 - hLift), (int)(xOut2 - whiteW - greenW), (int)y2);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW), (int)(y1 - hLift), (int)(xOut2 - whiteW), (int)(y2 - hLift));
                    SDL_SetRenderDrawColor(ren, 155, 150, 138, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW), (int)(y1 - hLift), (int)xOut1, (int)(y1 - hLift));
                    // 内侧翠绿垂直立壁（严格垂直落地，笔直一面绿墙）
                    drawQuad(xOut1 - whiteW - greenW, y1, xOut1 - whiteW - greenW, y1 - hLift,
                             xOut2 - whiteW - greenW, y2 - hLift, xOut2 - whiteW - greenW, y2, {15, 118, 62, 255});
                    SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW - greenW), (int)(y1 - hLift), (int)(xOut2 - whiteW - greenW), (int)(y2 - hLift));
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW - greenW), (int)y1, (int)(xOut2 - whiteW - greenW), (int)y2);
                    // 最前端一张牌的垂直直角端面（内绿外白，标准长方体端面）
                    int ryTop = (int)std::round(y1 - hLift), ryBot = (int)std::round(y2 - hLift);
                    SDL_SetRenderDrawColor(ren, 120, 115, 104, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW), ryTop, (int)xOut1, ryTop);
                    SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW), ryBot, (int)xOut2, ryBot);
                    SDL_SetRenderDrawColor(ren, 8, 56, 30, 255);
                    SDL_RenderDrawLine(ren, (int)(xOut1 - whiteW - greenW), ryTop, (int)(xOut1 - whiteW), ryTop);
                    SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW - greenW), ryBot, (int)(xOut2 - whiteW), ryBot);
                    SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW - greenW), ryBot, (int)(xOut2 - whiteW - greenW), (int)std::round(y2));
                    if (k == cnt - 1) {
                        drawQuad(xOut2 - whiteW - greenW, y2 - hLift, xOut2 - whiteW, y2 - hLift,
                                 xOut2 - whiteW, y2, xOut2 - whiteW - greenW, y2, {13, 102, 54, 255});
                        drawQuad(xOut2 - whiteW, y2 - hLift, xOut2, y2 - hLift,
                                 xOut2, y2, xOut2 - whiteW, y2, {216, 210, 194, 255});
                        SDL_SetRenderDrawColor(ren, 145, 140, 128, 255);
                        SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW), (int)(y2 - hLift), (int)(xOut2 - whiteW), (int)y2);
                        SDL_SetRenderDrawColor(ren, 10, 70, 38, 255);
                        SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW - greenW), (int)y2, (int)xOut2, (int)y2);
                        SDL_RenderDrawLine(ren, (int)(xOut2 - whiteW - greenW), (int)(y2 - hLift), (int)(xOut2 - whiteW - greenW), (int)y2);
                        SDL_RenderDrawLine(ren, (int)xOut2, (int)(y2 - hLift), (int)xOut2, (int)y2);
                    }
                }
            }
            float curRightY = rightMeldStartY;
            for (size_t idx = 0; idx < ais.at(0).melds.size(); ++idx) {
                const auto& m = ais.at(0).melds.at(idx);
                for (size_t k = 0; k < m.tiles.size(); ++k) {
                    float ty = curRightY + k * 20.0f;
                    float tx = 978.0f + (ty - 144.0f) * 0.36111f;
                    if (m.type == 3 && (k == 0 || k == 3)) drawSlantedBackTile(tx, ty, 38.0f, 20.5f, false, k + 1 == m.tiles.size(), k == 0);
                    else drawSlantedSideTile(m.tiles.at(k), tx, ty, 38.0f, 20.5f, false, false, k + 1 == m.tiles.size(), k == 0);
                }
                curRightY += m.tiles.size() * 23.0f + 8.0f;
            }
        }

        // 1. 2.5D 透视梯形内盘
        SDL_Rect centerHub = {compassCx - 37, compassCy - 19, 74, 38};
        drawQuad(compassCx-34, compassCy-19, compassCx+34, compassCy-19, compassCx+39, compassCy+19, compassCx-39, compassCy+19, (gThemeMode==1)?SDL_Color{38,16,22,245}:SDL_Color{10,42,26,245});
        SDL_SetRenderDrawColor(ren, 234, 179, 8, 255);
        SDL_RenderDrawLine(ren, compassCx-34, compassCy-19, compassCx+34, compassCy-19); SDL_RenderDrawLine(ren, compassCx+34, compassCy-19, compassCx+39, compassCy+19);
        SDL_RenderDrawLine(ren, compassCx+39, compassCy+19, compassCx-39, compassCy+19); SDL_RenderDrawLine(ren, compassCx-39, compassCy+19, compassCx-34, compassCy-19);
        std::vector<std::string> hubLines;
        const char* modeShortNames[10] = {
            "台湾16张", "日本立直", "四川血战", "广东推倒", "四川血流",
            "经典大众", "红中赖子", "上海敲麻", "天津麻将", "南昌麻将"
        };
        std::string mTitle = (gameMode >= 0 && gameMode < 10) ? modeShortNames[gameMode] : "经典大众";
        hubLines = {mTitle, "余 " + std::to_string(wall.size()) + " 张"};

        TTF_Font* hf = fontCompassSm ? fontCompassSm : (fontTag ? fontTag : fontSmall);
        int lineStep = 15;
        int startLineY = centerHub.y + 3;
        for (size_t li = 0; li < hubLines.size(); ++li) {
            SDL_Color lCol = (li == 0) ? cGold : ((li + 1 == hubLines.size()) ? cWhite : cCyan);
            int lw = 0, lh = 0;
            TTF_SizeUTF8(hf, hubLines[li].c_str(), &lw, &lh); lw /= 2; lh /= 2;
            drawText(ren, hf, hubLines[li], centerHub.x + (centerHub.w - lw) / 2 + (li == 1 ? 5 : 0), startLineY + (int)li * lineStep, lCol);
        }

        // 2. 绘制四家各自门前顺序牌河（复刻《雀魂》2.5D 立体长方体透视 + 灭点斜切 + 双色厚壁）
        auto drawSeatRiver = [&](int seat) {
            int sz = (int)seatDiscards[seat].size();
            int maxShow = (seat == 1 || seat == 3) ? 12 : 15;
            int st = std::max(0, sz - maxShow);
            int curCount = sz - st;
            if (curCount <= 0) return;

            // 严格按 Y 坐标由远及近（从小到大）排序绘制，确保近处牌自然遮挡远处牌底边厚度！
            std::vector<int> order(curCount);
            for (int k = 0; k < curCount; ++k) order[k] = k;
            auto getTilePos = [&](int idx, float& rx, float& ry, float& rw, float& rh, double& ang, bool& showBot) {
                if (seat == 3) {
                    int col = idx % 6, row = idx / 6;
                    rw = 33.0f; rh = 45.0f; ang = 0.0;
                    rx = 538.0f + col * 34.0f;
                    ry = 410.0f + row * 45.0f;
                    showBot = (row == 1 || idx + 6 >= curCount);
                } else if (seat == 1) {
                    int col = idx % 6, row = idx / 6;
                    rw = 32.0f; rh = 44.0f; ang = 180.0;
                    rx = 541.0f + (5 - col) * 33.0f;
                    ry = 236.0f - row * 44.0f;
                    showBot = (row == 0);
                } else if (seat == 2) {
                    int row = idx % 5, col = idx / 5;
                    rw = 42.0f; rh = 25.0f; ang = 90.0;
                    ry = 282.0f + row * 25.0f;
                    rx = 488.0f - col * 44.0f - (ry - 282.0f) * 0.24f;
                    showBot = (row == 4 || idx == curCount - 1);
                } else {
                    int row = idx % 5, col = idx / 5;
                    rw = 42.0f; rh = 25.0f; ang = 270.0;
                    int rVis = 4 - row;
                    ry = 282.0f + rVis * 25.0f;
                    rx = 752.0f + col * 44.0f + (ry - 282.0f) * 0.24f;
                    showBot = (rVis == 4 || row == 0);
                }
            };
            std::sort(order.begin(), order.end(), [&](int a, int b) {
                float xa, ya, wa, ha, xb, yb, wb, hb; double aa, ab; bool sa, sb;
                getTilePos(a, xa, ya, wa, ha, aa, sa);
                getTilePos(b, xb, yb, wb, hb, ab, sb);
                return ya < yb;
            });
            for (int idx : order) {
                int realI = st + idx;
                if (gHandAnim.active && gHandAnim.mode == 0 && gHandAnim.seat == seat && realI == sz - 1) continue;
                bool isLatest = (seat == lastDiscardSeat && realI == sz - 1);
                float rx, ry, rw, rh; double ang; bool showBot;
                getTilePos(idx, rx, ry, rw, rh, ang, showBot);
                drawRiver3DTile(seatDiscards[seat].at(realI), rx, ry, rw, rh, ang, isLatest, seat, showBot);
            }
        };

        drawSeatRiver(1); // 对家牌河
        drawSeatRiver(3); // 你的牌河
        drawSeatRiver(2); // 上家牌河
        drawSeatRiver(0); // 下家牌河

        // 四家红金【庄】字徽章显示（紧挨上家/下家徽章右侧并排；玩家坐庄时落在第一张手牌正上方）
        auto drawDealerBadge = [&](int bx, int by, int h = 20) {
            SDL_Rect db = {bx, by, 52, h};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &db);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &db);
            drawText(ren, fontTag ? fontTag : fontSmall, streakCount > 0 ? ("连" + std::to_string(streakCount) + "庄") : "庄家", bx + 11, by + 1, cGold);
        };
        if (dealerSeat == 1) drawDealerBadge(379, 102, 20);
        else if (dealerSeat == 2) drawDealerBadge(79, 220, 20);
        else if (dealerSeat == 0) drawDealerBadge(1203, 220, 20);
        else if (dealerSeat == 3) drawDealerBadge(115, 534, 22); // 玩家坐庄：稳稳落在第一张手牌正上方
        if (gameMode == 7) {
            auto drawKnockBadge = [&](int kx, int ky) {
                SDL_Rect kb = {kx, ky, 66, 24};
                SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &kb);
                SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &kb);
                drawText(ren, fontTag ? fontTag : fontSmall, "已敲牌", kx + 10, ky + 3, cYellow);
            };
            if (seatKnocked[1]) drawKnockBadge(375, 70);
            if (seatKnocked[2]) drawKnockBadge(140, 184);
            if (seatKnocked[0]) drawKnockBadge(1074, 184);
            if (seatKnocked[3]) drawKnockBadge(92, 496);
        }
        if (phase != 5 && (gameMode == 1 || gameMode == 6 || gameMode == 8 || gameMode == 9)) {
            auto drawTopIndicatorCard = [&](int ix, int iy, const Tile& itile, const std::string& tagTxt, SDL_Color tagBg) {
                SDL_Rect cardR = {ix, iy, 36, 48};
                drawMahjongTile(ren, fontSmall, fontSmall, itile, cardR, true, 0);
                TTF_Font* tf = fontTag ? fontTag : fontSmall;
                SDL_Rect bdg = {ix + cardR.w - 16, iy, 16, 16};
                SDL_SetRenderDrawColor(ren, tagBg.r, tagBg.g, tagBg.b, 255); SDL_RenderFillRect(ren, &bdg);
                SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &bdg);
                drawText(ren, tf, tagTxt, bdg.x + 1, bdg.y - 1, cYellow);
            };
            if (gameMode == 8) {
                drawTopIndicatorCard(228, 46, tjHunTile, "混", {185, 28, 28, 255});
            } else if (gameMode == 9) {
                drawTopIndicatorCard(228, 46, ncUpJing, "正", {185, 28, 28, 255});
                drawTopIndicatorCard(270, 46, ncDnJing, "副", {126, 34, 206, 255});
            } else if (gameMode == 6) {
                drawTopIndicatorCard(228, 46, {3, 5, "中"}, "赖", {185, 28, 28, 255});
            } else if (gameMode == 1) {
                drawTopIndicatorCard(228, 46, actualDora, "宝", {180, 83, 9, 255});
            }
        }
        if ((gameMode == 2 || gameMode == 4) && phase != 4 && phase != 5) {
            auto drawVoidBadge = [&](int vx, int vy, int vSuit) {
                if (vSuit < 0 || vSuit > 2) return;
                SDL_Rect vb = {vx, vy, 54, 24};
                SDL_SetRenderDrawColor(ren, 153, 27, 27, 245); SDL_RenderFillRect(ren, &vb);
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &vb);
                drawText(ren, fontTag ? fontTag : fontSmall, "缺" + suitNameCN(vSuit), vx + 11, vy + 3, cYellow);
            };
            drawVoidBadge(338, 44, voidSuit.at(1));   // 对家头像左上旁
            drawVoidBadge(126, 168, voidSuit.at(2));  // 上家头像右侧旁
            drawVoidBadge(1100, 168, voidSuit.at(0)); // 下家头像左侧旁
            drawVoidBadge(54, 526, voidSuit.at(3));   // 玩家左下区域上方
        }
        if (gameMode == 2 || gameMode == 4) {
            auto drawWonBadge = [&](int wx, int wy) {
                SDL_Rect wb = {wx, wy, 66, 24};
                SDL_SetRenderDrawColor(ren, 180, 83, 9, 255); SDL_RenderFillRect(ren, &wb);
                SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &wb);
                drawText(ren, fontTag ? fontTag : fontSmall, gameMode == 4 ? "连胡中" : "已胡牌", wx + 10, wy + 3, cYellow);
            };
            if (hasWonSeat[1] || (gameMode == 4 && aiXueliuAuto[1])) drawWonBadge(375, 70);
            if (hasWonSeat[2] || (gameMode == 4 && aiXueliuAuto[2])) drawWonBadge(165, 226);
            if (hasWonSeat[0] || (gameMode == 4 && aiXueliuAuto[0])) drawWonBadge(1055, 226);
            if (hasWonSeat[3] || playerXueliuAuto) drawWonBadge(92, 496);
        }

        if (phase == 5) {
            SDL_Rect dBox = {430, 220, 420, 195};
            SDL_SetRenderDrawColor(ren, 110, 22, 26, 248); SDL_RenderFillRect(ren, &dBox);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &dBox);
            drawText(ren, fontBig, diceNeedPickDealer ? "开局掷骰定庄中..." : "庄家掷骰开门中...", dBox.x + 115, dBox.y + 18, cGold);
            drawSingleDie(ren, dBox.x + 115, dBox.y + 68, 76, dice1);
            drawSingleDie(ren, dBox.x + 230, dBox.y + 68, 76, dice2);
            drawText(ren, fontSmall, "点数合计: " + std::to_string(dice1 + dice2) + " 点", dBox.x + 145, dBox.y + 160, cWhite);
        }

        if (phase == 4) {
            SDL_Rect dqBox = {290, 210, 700, 220};
            SDL_SetRenderDrawColor(ren, 65, 18, 22, 248);
            SDL_RenderFillRect(ren, &dqBox);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &dqBox);

            drawText(ren, fontBig, (gameMode == 4 ? "四川血流成河" : "四川血战到底") + std::string("：请选择本局【定缺花色】"), dqBox.x + 115, dqBox.y + 20, cGold);
            drawText(ren, fontSmall, "点击选择要弃用的花色开始打牌", dqBox.x + 215, dqBox.y + 62, cCyan);

            std::vector<std::string> dqNames = {"定缺【万子】", "定缺【筒子】", "定缺【条子】"};
            for (int s = 0; s < 3; ++s) {
                int cntS = 0;
                for (const auto& t : playerHand) if (t.suit == s) cntS++;
                SDL_Rect btn = {dqBox.x + 45 + s * 210, dqBox.y + 108, 190, 82};
                bool sel = (dingQueCursor == s);
                SDL_SetRenderDrawColor(ren, sel ? 254 : 30, sel ? 240 : 60, sel ? 138 : 40, 255);
                SDL_RenderFillRect(ren, &btn);
                drawText(ren, fontBig, dqNames.at(s), btn.x + 25, btn.y + 14, sel ? cDark : cWhite);
                drawText(ren, fontSmall, "手牌有 " + std::to_string(cntS) + " 张", btn.x + 42, btn.y + 50, sel ? cDark : cGold);
            }
        }

        if (phase == 2) {
            // 紧贴【吃碰杠胡 / 取消】按钮正上方悬浮，视线零跳转
            int capY = 416;
            SDL_Rect cap = {400, capY, 480, 36};
            int r = 18;
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 136, 19, 24, 205);

            // 绘制圆角胶囊主体与左右半圆端盖
            SDL_Rect midRect = {cap.x + r, cap.y, cap.w - 2 * r, cap.h};
            SDL_RenderFillRect(ren, &midRect);
            for (int dy = -r; dy <= r; ++dy) {
                int dx = (int)std::sqrt((double)(r * r - dy * dy));
                SDL_RenderDrawLine(ren, cap.x + r - dx, cap.y + r + dy, cap.x + r, cap.y + r + dy);
                SDL_RenderDrawLine(ren, cap.x + cap.w - r, cap.y + r + dy, cap.x + cap.w - r + dx, cap.y + r + dy);
            }

            // 金色细描边增加精致感
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 220);
            SDL_RenderDrawLine(ren, cap.x + r, cap.y, cap.x + cap.w - r, cap.y);
            SDL_RenderDrawLine(ren, cap.x + r, cap.y + cap.h, cap.x + cap.w - r, cap.y + cap.h);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

            std::string capText = "【" + lastDiscard.label + "】" + statusMsg;
            drawText(ren, fontSmall, capText, cap.x + 24, cap.y + 7, cYellow);
        }

        std::string infoLine = "";
        if (playerRiichiDeclared) infoLine += "(已立直) ";
        if (phase == 0 && !playerRiichiDeclared) {
            std::string gangNotice = "";
            for (const auto& t : playerHand) {
                if ((gameMode == 2 || gameMode == 4) && t.suit == voidSuit.at(3)) continue;
                if (countTile(playerHand, t) == 4) {
                    gangNotice = "★ 手牌有四张【" + t.label + "】可暗杠！点此开杠 ★";
                    break;
                }
            }
            for (const auto& m : playerMelds) {
                Tile firstTile = m.tiles.at(0);
                if (m.type == 1 && hasTileVal(playerHand, firstTile.suit, firstTile.val)) {
                    gangNotice = "★ 摸到碰牌【" + firstTile.label + "】可加杠！点此开杠 ★";
                    break;
                }
            }
            if (gameMode == 1) {
                bool menQing = true;
                for (const auto& m : playerMelds) if (m.type != 3) menQing = false;
                auto tempHand = playerHand;
                if (!tempHand.empty()) tempHand.erase(tempHand.begin() + cursor);
                if (menQing && playerScore >= 1000 && !getTenpaiTiles(tempHand, true).empty()) {
                    infoLine += "(打出此牌听牌！可点上方按钮立直) ";
                }
            }
        } else if (phase == 1 || phase == 2) {
            int lSuit = (gameMode == 6) ? 3 : (gameMode == 8 ? tjHunTile.suit : -1);
            int lVal  = (gameMode == 6) ? 5 : (gameMode == 8 ? tjHunTile.val  : -1);
            auto waits = getTenpaiTiles(playerHand, allow7, lSuit, lVal);
            if (!waits.empty()) {
                infoLine += "已听牌！胡：";
                for (size_t i = 0; i < waits.size(); ++i) infoLine += waits.at(i).label + (i + 1 < waits.size() ? "、" : "");
            }
        }
        if (!infoLine.empty()) drawText(ren, fontSmall, infoLine, 35, 476, cCyan);

   int baseLeft = 118;
   int drawX = baseLeft;
   if (!playerMelds.empty()) {
       for (size_t idx = 0; idx < playerMelds.size(); ++idx) {
           const auto& m = playerMelds.at(idx);
           int ox = baseLeft + (idx % 2) * 180;
           int oy = 564 + (idx / 2) * 64;
           for (size_t k = 0; k < m.tiles.size(); ++k) {
               bool hidden = (m.type == 3 && (k == 0 || k == 3));
               SDL_Rect mRect = {ox + (int)k * 40, oy, 38, 56};
               if (hidden) drawTileBack3D(ren, mRect, 0);
               else drawMahjongTile(ren, fontSmall, fontSmall, m.tiles.at(k), mRect, false);
           }
       }
       drawX = baseLeft + (playerMelds.size() == 1 ? 175 : 352);
   }

   bool hasDrawnTile = ((phase == 0 || (phase == 3 && lastWinResult.winnerSeat == 3)) && (playerHand.size() % 3 == 2));
   int rightLimit = 1190;
   int cardGap = 2;
   int availW = rightLimit - drawX - (hasDrawnTile ? 18 : 0);
   int cardW = std::min(64, availW / std::max(1, (int)playerHand.size()) - cardGap);
   int totalHandW = (int)playerHand.size() * (cardW + cardGap) - cardGap + (hasDrawnTile ? 18 : 0);
   drawX += std::max(0, (rightLimit - drawX - totalHandW) / 2);
        int visiblePlayerCards = (int)playerHand.size();
        if (phase == 5) {
            Uint32 el = SDL_GetTicks() - diceAnimStart;
            if (el < 1400) visiblePlayerCards = 0;
            else {
                int step = (int)((el - 1400) / 220) + 1;
                visiblePlayerCards = std::min((int)playerHand.size(), step * 4);
            }
        }
        std::vector<int> drawOrder;
        int selIdx = -1;
        int midIdx = visiblePlayerCards / 2;
        for (int i = 0; i < midIdx; ++i) drawOrder.push_back(i);
        for (int i = visiblePlayerCards - 1; i >= midIdx; --i) drawOrder.push_back(i);
        for (int i : drawOrder) {
            bool isLastDrawnPeek = (gHandAnim.active && gHandAnim.mode == 1 && i == (int)playerHand.size() - 1);
            bool selected = (i == cursor && phase == 0) || (phase == 3 && lastWinResult.winnerSeat == 3 && i == (int)playerHand.size() - 1);
            if (i == cursor) {
                int extraGap = (hasDrawnTile && i == (int)playerHand.size() - 1) ? 18 : 0;
                gLastSelectedCardX = drawX + i * (cardW + cardGap) + extraGap + cardW / 2;
            }
            if (selected) { selIdx = i; continue; }
            if (!isLastDrawnPeek) {
                int extraGap = (hasDrawnTile && i == (int)playerHand.size() - 1) ? 18 : 0;
                SDL_Rect card = {drawX + i * (cardW + cardGap) + extraGap, 581, cardW, 105};
                const Tile& curT = playerHand.at(i);
                drawMahjongTile(ren, fontTileLg ? fontTileLg : fontBig, fontTileMd ? fontTileMd : fontSmall, curT, card, false, 1);
                std::string spBadge = "";
                SDL_Color spBg = {185, 28, 28, 255};
                if (gameMode == 8 && curT == tjHunTile) spBadge = "混";
                else if (gameMode == 6 && curT.suit == 3 && curT.val == 5) spBadge = "赖";
                else if (gameMode == 9 && curT == ncUpJing) spBadge = "精";
                else if (gameMode == 9 && curT == ncDnJing) { spBadge = "精"; spBg = {126, 34, 206, 255}; }
                else if (gameMode == 1 && curT == actualDora) { spBadge = "宝"; spBg = {180, 83, 9, 255}; }
                if (!spBadge.empty()) {
                    SDL_Rect sb = {card.x + card.w - 21, card.y + 2, 19, 19};
                    SDL_SetRenderDrawColor(ren, spBg.r, spBg.g, spBg.b, 255); SDL_RenderFillRect(ren, &sb);
                    SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &sb);
                    TTF_Font* rf = fontTag ? fontTag : fontSmall;
                    drawText(ren, rf, spBadge, sb.x + 2, sb.y + 1, cYellow);
                }
                if (phase == 0 && gEnableDiscardHint == 1 && i == gRecommendedIdx && !playerRiichiDeclared) {
                    SDL_Rect recTag = {card.x + card.w / 2 - 12, card.y - 18, 24, 18};
                    SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &recTag);
                    SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &recTag);
                    TTF_Font* rf = fontTag ? fontTag : fontSmall;
                    drawText(ren, rf, "荐", recTag.x + 4, recTag.y, cYellow);
                }
            }
        }
        if (selIdx >= 0) {
            bool isLastDrawnPeek = (gHandAnim.active && gHandAnim.mode == 1 && selIdx == (int)playerHand.size() - 1);
            if (!isLastDrawnPeek) {
                int extraGap = (hasDrawnTile && selIdx == (int)playerHand.size() - 1) ? 18 : 0;
                SDL_Rect card = {drawX + selIdx * (cardW + cardGap) + extraGap, 551, cardW, 105};
                const Tile& curT = playerHand.at(selIdx);
                drawMahjongTile(ren, fontTileLg ? fontTileLg : fontBig, fontTileMd ? fontTileMd : fontSmall, curT, card, true, 1);
                std::string spBadge = "";
                SDL_Color spBg = {185, 28, 28, 255};
                if (gameMode == 8 && curT == tjHunTile) spBadge = "混";
                else if (gameMode == 6 && curT.suit == 3 && curT.val == 5) spBadge = "赖";
                else if (gameMode == 9 && curT == ncUpJing) spBadge = "精";
                else if (gameMode == 9 && curT == ncDnJing) { spBadge = "精"; spBg = {126, 34, 206, 255}; }
                else if (gameMode == 1 && curT == actualDora) { spBadge = "宝"; spBg = {180, 83, 9, 255}; }
                if (!spBadge.empty()) {
                    SDL_Rect sb = {card.x + card.w - 21, card.y + 2, 19, 19};
                    SDL_SetRenderDrawColor(ren, spBg.r, spBg.g, spBg.b, 255); SDL_RenderFillRect(ren, &sb);
                    SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &sb);
                    TTF_Font* rf = fontTag ? fontTag : fontSmall;
                    drawText(ren, rf, spBadge, sb.x + 2, sb.y + 1, cYellow);
                }
                if (phase == 0 && gEnableDiscardHint == 1 && selIdx == gRecommendedIdx && !playerRiichiDeclared) {
                    SDL_Rect recTag = {card.x + card.w / 2 - 12, card.y - 18, 24, 18};
                    SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &recTag);
                    SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &recTag);
                    TTF_Font* rf = fontTag ? fontTag : fontSmall;
                    drawText(ren, rf, "荐", recTag.x + 4, recTag.y, cYellow);
                }
            }
        }
        auto drawCapsuleV = [&](int cx, int yTop, int yBot, int r, SDL_Color col, SDL_Color shade) {
            if (yTop > yBot) std::swap(yTop, yBot);
            drawCircle(ren, cx, yTop, r, shade);
            drawCircle(ren, cx, yBot, r, shade);
            SDL_SetRenderDrawColor(ren, shade.r, shade.g, shade.b, 255);
            SDL_Rect bdOut = {cx - r, yTop, r * 2 + 1, yBot - yTop};
            SDL_RenderFillRect(ren, &bdOut);
            int rIn = std::max(1, r - 1);
            drawCircle(ren, cx, yTop, rIn, col);
            drawCircle(ren, cx, yBot, rIn, col);
            SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
            SDL_Rect bdIn = {cx - rIn, yTop, rIn * 2 + 1, yBot - yTop};
            SDL_RenderFillRect(ren, &bdIn);
        };
        auto drawCapsuleH = [&](int xLeft, int xRight, int cy, int r, SDL_Color col, SDL_Color shade) {
            if (xLeft > xRight) std::swap(xLeft, xRight);
            drawCircle(ren, xLeft, cy, r, shade);
            drawCircle(ren, xRight, cy, r, shade);
            SDL_SetRenderDrawColor(ren, shade.r, shade.g, shade.b, 255);
            SDL_Rect bdOut = {xLeft, cy - r, xRight - xLeft, r * 2 + 1};
            SDL_RenderFillRect(ren, &bdOut);
            int rIn = std::max(1, r - 1);
            drawCircle(ren, xLeft, cy, rIn, col);
            drawCircle(ren, xRight, cy, rIn, col);
            SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, 255);
            SDL_Rect bdIn = {xLeft, cy - rIn, xRight - xLeft, rIn * 2 + 1};
            SDL_RenderFillRect(ren, &bdIn);
        };

        if (phase == 0 && !playerHand.empty() && !gHandAnim.active) {
            int fx = gLastSelectedCardX;
            int fy = 656;
            bool isFem = (gPlayerGender == 1);
            SDL_Color skin   = isFem ? SDL_Color{255, 224, 206, 255} : SDL_Color{236, 198, 168, 255};
            SDL_Color shade  = isFem ? SDL_Color{218, 168, 148, 255} : SDL_Color{188, 145, 115, 255};
            SDL_Color hiSkin = isFem ? SDL_Color{255, 240, 230, 255} : SDL_Color{248, 216, 190, 255};
            SDL_Color sleeve = isFem ? SDL_Color{145, 24, 42, 255}   : SDL_Color{26, 36, 56, 255};

            // 圆润大拇指（左侧自然斜伸）
            drawCapsuleV(fx - 20, fy + 6, fy + 26, 7, skin, shade);
            // 纤细食指（指尖圆润点在选中牌底边，带指节高光与美甲）
            drawCapsuleV(fx, fy - 24, fy + 16, 7, skin, shade);
            drawCircle(ren, fx, fy - 6, 3, hiSkin);
            if (isFem) drawCircle(ren, fx, fy - 23, 4, {244, 114, 182, 255});
            // 其余三根自然微曲的手指
            drawCapsuleV(fx + 14, fy - 4, fy + 18, 6, skin, shade);
            drawCapsuleV(fx + 27, fy + 0, fy + 20, 6, skin, shade);
            drawCapsuleV(fx + 39, fy + 5, fy + 22, 5, skin, shade);
            // 圆润手掌与手背高光
            drawCapsuleH(fx - 12, fx + 34, fy + 24, 18, skin, shade);
            drawCapsuleH(fx - 6, fx + 26, fy + 21, 10, hiSkin, hiSkin);
            // 翡翠玉镯 / 白玉扳指手环 + 鎏金滚边丝绸袖口
            drawCapsuleH(fx - 14, fx + 34, fy + 44, 5, isFem ? SDL_Color{52, 211, 153, 255} : SDL_Color{236, 253, 245, 255}, {20, 120, 80, 255});
            SDL_Rect slv = {fx - 22, fy + 49, 68, 36};
            SDL_SetRenderDrawColor(ren, sleeve.r, sleeve.g, sleeve.b, 255); SDL_RenderFillRect(ren, &slv);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &slv);
            SDL_RenderDrawLine(ren, slv.x + 4, slv.y + 4, slv.x + slv.w - 4, slv.y + 4);
        }
        if (phase == 3 && hasWinPanel && lastWinResult.title.find("流局") == std::string::npos) {
            int wSeat = lastWinResult.winnerSeat;
            std::string stampTxt = lastWinIsSelfDraw ? "自 摸 ！" : "胡 牌 ！";
            int sx = 640, sy = 492;
            if (wSeat == 0) { sx = 1197; sy = 324; }      // 下家人物信息方块正下方
            else if (wSeat == 1) { sx = 278; sy = 50; }   // 对家圆形头像正左边
            else if (wSeat == 2) { sx = 83; sy = 324; }    // 上家人物信息方块正下方
            else if (wSeat == 3) { sx = 640; sy = 506; }  // 玩家手牌正上方

            SDL_Rect stampBg = {sx - 76, sy, 152, 48};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 252);
            SDL_RenderFillRect(ren, &stampBg);
            SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
            SDL_RenderDrawRect(ren, &stampBg);
            SDL_Rect stampIn = {stampBg.x + 3, stampBg.y + 3, stampBg.w - 6, stampBg.h - 6};
            SDL_RenderDrawRect(ren, &stampIn);
            int tw = 0, th = 0;
            TTF_SizeUTF8(fontTitle, stampTxt.c_str(), &tw, &th); tw /= 2; th /= 2;
            drawText(ren, fontTitle, stampTxt, sx - tw / 2, stampBg.y + (stampBg.h - th) / 2, cYellow);
        }
        if (phase == 3 && hasWinPanel && hideWinPanelForReview) {
            SDL_Rect gBtnRestore = {410, 674, 215, 38};
            SDL_SetRenderDrawColor(ren, 21, 128, 61, 245); SDL_RenderFillRect(ren, &gBtnRestore);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnRestore);
            drawText(ren, fontSmall, "显示结算明细 (B)", gBtnRestore.x + 32, gBtnRestore.y + 8, cWhite);

            SDL_Rect gBtnNextMin = {655, 674, 215, 38};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 245); SDL_RenderFillRect(ren, &gBtnNextMin);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnNextMin);
            drawText(ren, fontSmall, matchOverByBankrupt ? "重新开始比赛" : "下一局 / 继续", gBtnNextMin.x + 44, gBtnNextMin.y + 8, cWhite);
        }
        if (phase == 3 && hasWinPanel && !hideWinPanelForReview) {
            // 紧凑居中悬浮框，四家摊牌全部完整露在框外
            SDL_Rect panel = {270, 200, 740, 246};
            SDL_SetRenderDrawColor(ren, lastWinResult.winnerSeat == 3 ? 115 : 32, 22, 24, 246);
            SDL_RenderFillRect(ren, &panel);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &panel);

            if (!showWallReview && matchOverByBankrupt) {
                drawText(ren, fontBig, lastWinResult.title + " — 最终雀神排行榜", panel.x + 24, panel.y + 12, cGold);
                struct RankRow { std::string name; int score; bool isPlayer; };
                std::vector<RankRow> ranks = {
                    {"你 (玩家)", playerScore, true},
                    {ais.at(0).name, ais.at(0).score, false},
                    {ais.at(1).name, ais.at(1).score, false},
                    {ais.at(2).name, ais.at(2).score, false}
                };
                std::sort(ranks.begin(), ranks.end(), [](const RankRow& a, const RankRow& b) { return a.score > b.score; });
                std::vector<std::string> medals = {"【冠军雀神】", "【亚军】", "【季军】", "【破产/殿军】"};
                for (int r = 0; r < 4; ++r) {
                    int ry = panel.y + 52 + r * 46;
                    SDL_Rect rowBg = {panel.x + 24, ry, panel.w - 48, 38};
                    SDL_SetRenderDrawColor(ren, r == 0 ? 146 : 24, r == 0 ? 64 : 38, r == 0 ? 14 : 32, 230);
                    SDL_RenderFillRect(ren, &rowBg);
                    if (r == 0 || ranks[r].isPlayer) {
                        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
                        SDL_RenderDrawRect(ren, &rowBg);
                    }
                    int diff = ranks[r].score - 30000;
                    std::string diffStr = (diff >= 0 ? "+" : "") + std::to_string(diff);
                    drawText(ren, fontBig, medals[r] + "  " + ranks[r].name, rowBg.x + 14, ry + 9, r == 0 ? cYellow : cWhite);
                    drawText(ren, fontBig, "最终: " + std::to_string(ranks[r].score) + " (" + diffStr + ")", rowBg.x + 370, ry + 9, diff >= 0 ? cGold : cCyan);
                }
            } else if (!showWallReview) {
                drawText(ren, fontBig, lastWinResult.title, panel.x + 24, panel.y + 14, cGold);

                std::vector<int> netDeltas = {
                    ais.at(0).score - roundStartScores.at(0),
                    ais.at(1).score - roundStartScores.at(1),
                    ais.at(2).score - roundStartScores.at(2),
                    playerScore - roundStartScores.at(3)
                };
                auto fmtDelta = [](int d) -> std::string { return (d >= 0 ? "+" : "") + std::to_string(d); };
                std::string netLine = "本局盈亏：你" + fmtDelta(netDeltas.at(3)) +
                                      "  |  下家" + fmtDelta(netDeltas.at(0)) +
                                      "  |  对家" + fmtDelta(netDeltas.at(1)) +
                                      "  |  上家" + fmtDelta(netDeltas.at(2));

                TTF_Font* wf = fontBig;
                int wLineH = std::max(25, TTF_FontLineSkip(wf) / 2);
                SDL_RenderSetClipRect(ren, &panel);
                if ((gameMode == 2 || gameMode == 4) && !xuezhanLogs.empty()) {
                    int totLogs = (int)xuezhanLogs.size();
                    int visibleRows = 3;
                    int maxScr = std::max(0, totLogs - visibleRows);
                    if (winLogScroll > maxScr) winLogScroll = maxScr;
                    int endLog = std::min(totLogs, winLogScroll + visibleRows);

                    SDL_Rect listClip = {panel.x + 18, panel.y + 44, panel.w - 46, 114};
                    SDL_RenderSetClipRect(ren, &listClip);
                    int curY = panel.y + 46;
                    for (int idx = winLogScroll; idx < endLog; ++idx) {
                        std::string itemStr = std::to_string(idx + 1) + ". " + xuezhanLogs.at(idx);
                        int tw = 0, th = 0;
                        TTF_SizeUTF8(wf, itemStr.c_str(), &tw, &th); tw /= 2; th /= 2;
                        int linesNeeded = std::max(1, (tw + (listClip.w - 16)) / (listClip.w - 10));
                        drawTextWrapped(ren, wf, itemStr, panel.x + 22, curY, listClip.w - 10, (idx % 2 == 0) ? cWhite : cCyan);
                        curY += linesNeeded * wLineH + 3;
                    }
                    SDL_RenderSetClipRect(ren, &panel);

                    // 右侧鎏金可视化滚动条
                    if (maxScr > 0) {
                        SDL_Rect sbTrack = {panel.x + panel.w - 20, panel.y + 46, 8, 110};
                        SDL_SetRenderDrawColor(ren, 16, 48, 32, 255);
                        SDL_RenderFillRect(ren, &sbTrack);
                        SDL_SetRenderDrawColor(ren, 217, 155, 38, 180);
                        SDL_RenderDrawRect(ren, &sbTrack);
                        int thumbH = std::max(22, (sbTrack.h * visibleRows) / totLogs);
                        int thumbY = sbTrack.y + ((sbTrack.h - thumbH) * winLogScroll) / maxScr;
                        SDL_Rect sbThumb = {sbTrack.x + 1, thumbY, sbTrack.w - 2, thumbH};
                        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
                        SDL_RenderFillRect(ren, &sbThumb);
                        drawText(ren, wf, "↑↓滚动 (" + std::to_string(winLogScroll + 1) + "-" + std::to_string(endLog) + "/" + std::to_string(totLogs) + ")", panel.x + panel.w - 155, panel.y + 18, cCyan);
                    }
                    drawText(ren, wf, netLine, panel.x + 24, panel.y + 198, cGold);
                } else {
                    std::string detStr = "番型明细：" + lastWinResult.details;
                    int tw = 0, th = 0;
                    TTF_SizeUTF8(wf, detStr.c_str(), &tw, &th); tw /= 2; th /= 2;
                    int linesNeeded = std::max(1, (tw + (panel.w - 52)) / (panel.w - 48));
                    drawTextWrapped(ren, wf, detStr, panel.x + 24, panel.y + 48, panel.w - 48, cWhite);
                    int dynamicNetY = panel.y + 52 + linesNeeded * wLineH;
                    int netY = lastWinResult.horseTiles.empty() ? std::max(dynamicNetY, panel.y + 154) : std::min(dynamicNetY, panel.y + 116);
                    drawText(ren, wf, netLine, panel.x + 24, std::min(netY, panel.y + 198), cGold);
                }
                SDL_RenderSetClipRect(ren, nullptr);

                if (!lastWinResult.horseTiles.empty()) {
                    drawText(ren, fontSmall, "翻开买马牌：", panel.x + 24, panel.y + 156, cGold);
                    for (size_t h = 0; h < lastWinResult.horseTiles.size(); ++h) {
                        const Tile& ht = lastWinResult.horseTiles.at(h);
                        bool isHit = (ht.suit < 3 && (ht.val == 1 || ht.val == 5 || ht.val == 9)) ||
                                     (gameMode == 6 ? (ht.suit == 3 && ht.val == 5) : (ht.suit == 3 && ht.val == 1));
                        SDL_Rect hRect = {panel.x + 150 + (int)h * 56, panel.y + 136, 40, 54};
                        drawMahjongTile(ren, fontSmall, fontSmall, ht, hRect, isHit);
                        if (isHit) drawText(ren, fontSmall, "中!", hRect.x + 9, hRect.y + 56, cYellow);
                    }
                }
            } else {
                // 查看未摸出的剩余牌山复盘视图
                drawText(ren, fontBig, "剩余牌山复盘 (共剩 " + std::to_string(wall.size()) + " 张，按摸牌先后顺序)", panel.x + 24, panel.y + 12, cGold);
                if (wall.empty()) {
                    drawText(ren, fontBig, "本局牌山已全部摸光，无剩余牌张！", panel.x + 185, panel.y + 110, cCyan);
                } else {
                    int maxShow = std::min((int)wall.size(), 60); // 4排 × 15列
                    for (int idx = 0; idx < maxShow; ++idx) {
                        // wall.back() 是下一张原本要摸的牌
                        const Tile& wt = wall.at((int)wall.size() - 1 - idx);
                        int col = idx % 15, row = idx / 15;
                        SDL_Rect wr = {panel.x + 24 + col * 42, panel.y + 46 + row * 48, 38, 40};
                        drawMahjongTile(ren, fontSmall, fontSmall, wt, wr, idx == 0);
                    }
                    if ((int)wall.size() > 60) {
                        drawText(ren, fontSmall, "...后方还有 " + std::to_string((int)wall.size() - 60) + " 张未展示", panel.x + 480, panel.y + 16, cCyan);
                    }
                }
            }

            // 结算面板右上角醒目【×】收起按钮（点击或按B键收起面板查看完整牌河）
            SDL_Rect gBtnCloseWin = {panel.x + panel.w - 42, panel.y + 8, 34, 32};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &gBtnCloseWin);
            SDL_SetRenderDrawColor(ren, 254, 240, 138, 255); SDL_RenderDrawRect(ren, &gBtnCloseWin);
            drawText(ren, fontBig, "×", gBtnCloseWin.x + 10, gBtnCloseWin.y + 2, cYellow);

            // 结算面板下方双按钮（不挡任何人的牌）
            SDL_Rect gBtnWall = {370, 452, 240, 46};
            SDL_SetRenderDrawColor(ren, 30, 64, 175, 255); SDL_RenderFillRect(ren, &gBtnWall);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnWall);
            drawText(ren, fontBig, showWallReview ? "返回结算明细 (X)" : "查看牌山复盘 (X)", gBtnWall.x + 22, gBtnWall.y + 9, cWhite);

            SDL_Rect gBtnNext = {640, 452, 240, 46};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &gBtnNext);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnNext);
            drawText(ren, fontBig, matchOverByBankrupt ? "重新开始比赛" : "下一局 / 继续", gBtnNext.x + 42, gBtnNext.y + 9, cWhite);

            if (gameTopFocus < 0) {
                SDL_Rect wGlow = (winBtnFocus == 0) ? gBtnWall : gBtnNext;
                SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
                SDL_Rect g1 = {wGlow.x - 3, wGlow.y - 3, wGlow.w + 6, wGlow.h + 6};
                SDL_Rect g2 = {wGlow.x - 5, wGlow.y - 5, wGlow.w + 10, wGlow.h + 10};
                SDL_RenderDrawRect(ren, &g1);
                SDL_RenderDrawRect(ren, &g2);
            }
        }
        if (gWinFlashTimer > 0 && SDL_GetTicks() - gWinFlashTimer < 900) {
            Uint8 alpha = (Uint8)(140 * (900 - (SDL_GetTicks() - gWinFlashTimer)) / 900);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, 253, 224, 71, alpha);
            SDL_Rect flashRect = {0, 0, 1280, 720};
            SDL_RenderFillRect(ren, &flashRect);
        }

        if (phase == 3 && hasWinPanel && lastWinResult.title.find("流局") == std::string::npos && gParticles.size() < 35) {
            std::vector<SDL_Color> cols = (gThemeMode == 1)
                ? std::vector<SDL_Color>{{255, 223, 105, 255}, {245, 185, 65, 255}, {217, 145, 35, 255}, {110, 231, 183, 255}, {254, 243, 199, 255}}
                : std::vector<SDL_Color>{{253, 224, 71, 255}, {248, 113, 113, 255}, {96, 165, 250, 255}, {74, 222, 128, 255}, {251, 146, 60, 255}, {244, 114, 182, 255}};
            float burstX = 320.0f + (float)(std::rand() % 640);
            float burstY = 180.0f + (float)(std::rand() % 120);
            for (int i = 0; i < 65; ++i) {
                float angle = -3.14159f * (0.10f + 0.80f * (std::rand() % 100) / 100.0f);
                float speed = 9.0f + (std::rand() % 120) / 10.0f;
                gParticles.push_back({
                    burstX + (std::rand() % 60 - 30), burstY + (std::rand() % 40 - 20),
                    std::cos(angle) * speed, std::sin(angle) * speed - 6.0f,
                    10 + std::rand() % 7, 7 + std::rand() % 7,
                    cols.at(i % cols.size()), (float)(std::rand() % 628) / 100.0f,
                    0.24f + (float)(std::rand() % 20) / 100.0f
                });
            }
        }
        for (size_t i = 0; i < gParticles.size(); ) {
            auto& p = gParticles[i];
            p.x += p.vx;
            p.y += p.vy;
            p.vy += 0.42f;
            p.phase += p.spin;
            if (p.y > 740.0f) {
                gParticles.erase(gParticles.begin() + i);
            } else {
                float flip = std::abs(std::cos(p.phase));
                int curW = std::max(3, (int)(p.w * flip));
                Uint8 shine = (gThemeMode == 1 && flip > 0.85f) ? 255 : p.col.r;
                SDL_SetRenderDrawColor(ren, shine, p.col.g, p.col.b, 255);
                SDL_Rect pr = {(int)p.x + (p.w - curW) / 2, (int)p.y, curW, p.h};
                SDL_RenderFillRect(ren, &pr);
                ++i;
            }
        }

        SDL_Rect gBtnHint = {835, 6, 98, 32};
        SDL_SetRenderDrawColor(ren, gEnableDiscardHint == 1 ? 21 : 55, gEnableDiscardHint == 1 ? 128 : 65, gEnableDiscardHint == 1 ? 61 : 81, 255);
        SDL_RenderFillRect(ren, &gBtnHint);
        SDL_SetRenderDrawColor(ren, gEnableDiscardHint == 1 ? 251 : 156, gEnableDiscardHint == 1 ? 191 : 163, gEnableDiscardHint == 1 ? 36 : 175, 255);
        SDL_RenderDrawRect(ren, &gBtnHint);
        drawText(ren, fontSmall, gEnableDiscardHint == 1 ? "荐牌:开" : "荐牌:关", gBtnHint.x + 16, gBtnHint.y + 5, gEnableDiscardHint == 1 ? cYellow : cWhite);

        SDL_Rect gBtnTaunt = {945, 6, 98, 32}, gBtnSet = {1055, 6, 98, 32}, gBtnHome = {1165, 6, 98, 32};
        SDL_SetRenderDrawColor(ren, 30, 64, 175, 255); SDL_RenderFillRect(ren, &gBtnTaunt);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnTaunt);
        drawText(ren, fontSmall, "喊话互动", gBtnTaunt.x + 12, gBtnTaunt.y + 5, cCyan);

        SDL_SetRenderDrawColor(ren, 120, 53, 15, 255); SDL_RenderFillRect(ren, &gBtnSet);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnSet);
        drawText(ren, fontSmall, "游戏设置", gBtnSet.x + 12, gBtnSet.y + 5, cGold);

        SDL_SetRenderDrawColor(ren, 127, 29, 29, 255); SDL_RenderFillRect(ren, &gBtnHome);
        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnHome);
        drawText(ren, fontSmall, "返回大厅", gBtnHome.x + 12, gBtnHome.y + 5, cWhite);
        if (gameTopFocus == 0 || gameTopFocus == 1) {
            SDL_Rect fRect = (gameTopFocus == 0) ? gBtnSet : gBtnHome;
            SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
            SDL_Rect g1 = {fRect.x - 3, fRect.y - 3, fRect.w + 6, fRect.h + 6};
            SDL_Rect g2 = {fRect.x - 5, fRect.y - 5, fRect.w + 10, fRect.h + 10};
            SDL_RenderDrawRect(ren, &g1);
            SDL_RenderDrawRect(ren, &g2);
        }
        auto drawBtnGlowBox = [&](SDL_Rect r) {
            SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
            SDL_Rect g1 = {r.x - 3, r.y - 3, r.w + 6, r.h + 6};
            SDL_Rect g2 = {r.x - 5, r.y - 5, r.w + 10, r.h + 10};
            SDL_RenderDrawRect(ren, &g1);
            SDL_RenderDrawRect(ren, &g2);
        };
        if (!playerHand.empty() && playerHand.size() <= 2 && (phase == 0 || phase == 1) &&
            !playerRiichiDeclared && !(gameMode == 4 && playerXueliuAuto) && !(gameMode == 7 && seatKnocked[3])) {
            SDL_Rect gBtnHang = {505, 416, 270, 36};
            SDL_SetRenderDrawColor(ren, singleWaitAuto ? 185 : 21, singleWaitAuto ? 28 : 128, singleWaitAuto ? 28 : 61, 245);
            SDL_RenderFillRect(ren, &gBtnHang);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
            SDL_RenderDrawRect(ren, &gBtnHang);
            std::string hLbl = singleWaitAuto ? "取消单吊挂机 (1.8s滞留)" : "开启单吊挂机 (自动摸切)";
            int hw = 0, hh = 0; TTF_SizeUTF8(fontSmall, hLbl.c_str(), &hw, &hh); hw /= 2; hh /= 2;
            drawText(ren, fontSmall, hLbl, gBtnHang.x + (gBtnHang.w - hw) / 2, gBtnHang.y + 7, cYellow);
        }
        if (gameMode == 1 && phase == 0 && playerMelds.empty() && !playerRiichiDeclared) {
            SDL_Rect gBtnRiichi = {520, 485, 240, 44};
            SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &gBtnRiichi);
            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnRiichi);
            if (selfBtnFocus >= 0) drawBtnGlowBox(gBtnRiichi);
            drawText(ren, fontBig, "宣言立直 (-1000点)", gBtnRiichi.x + 22, gBtnRiichi.y + 8, cWhite);
        }
        if (gameMode == 7 && phase == 0 && !seatKnocked[3]) {
            auto tempH = playerHand;
            if (!tempH.empty() && cursor < (int)tempH.size()) tempH.erase(tempH.begin() + cursor);
            if (!getTenpaiTiles(tempH, false).empty()) {
                SDL_Rect gBtnKnock = {520, 485, 240, 44};
                SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &gBtnKnock);
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &gBtnKnock);
                if (selfBtnFocus >= 0) drawBtnGlowBox(gBtnKnock);
                drawText(ren, fontBig, "宣言敲牌！(听牌)", gBtnKnock.x + 36, gBtnKnock.y + 8, cWhite);
            }
        }
        if (phase == 2) {
            struct ReactBtnItem { int code; std::string label; SDL_Color bg; SDL_Color fg; };
            std::vector<ReactBtnItem> items;
            if (optHu)   items.push_back({1, "胡牌！", {234, 179, 8, 255}, {127, 29, 29, 255}});
            if (optGang) items.push_back({2, "明杠！", {29, 78, 216, 255}, cWhite});
            if (optPeng) items.push_back({3, "碰牌！", {185, 28, 28, 255}, cWhite});
            for (int ci = 0; ci < (int)optChis.size(); ++ci) {
                std::string cLbl = (optChis.size() == 1)
                    ? "吃牌！"
                    : ("吃" + makeTileLabel(lastDiscard.suit, optChis[ci].first) + makeTileLabel(lastDiscard.suit, optChis[ci].second));
                items.push_back({10 + ci, cLbl, {21, 128, 61, 255}, cWhite});
            }
            items.push_back({0, "取消 / 过", {55, 65, 81, 255}, cWhite});

            int btnW = 148, gap = 14;
            int totalW = (int)items.size() * btnW + ((int)items.size() - 1) * gap;
            int startX = 640 - totalW / 2;

            for (int idx = 0; idx < (int)items.size(); ++idx) {
                SDL_Rect b = {startX + idx * (btnW + gap), 460, btnW, 46};
                SDL_SetRenderDrawColor(ren, items[idx].bg.r, items[idx].bg.g, items[idx].bg.b, 255);
                SDL_RenderFillRect(ren, &b);
                SDL_SetRenderDrawColor(ren, items[idx].code == 0 ? 156 : 251, items[idx].code == 0 ? 163 : 191, items[idx].code == 0 ? 175 : 36, 255);
                SDL_RenderDrawRect(ren, &b);

                int txtX = b.x + (btnW - (int)items[idx].label.size() * 8) / 2;
                drawText(ren, fontBig, items[idx].label, std::max(b.x + 10, txtX), b.y + 9, items[idx].fg);

                if (idx == reactBtnCursor) {
                    SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
                    SDL_Rect g1 = {b.x - 3, b.y - 3, b.w + 6, b.h + 6};
                    SDL_Rect g2 = {b.x - 5, b.y - 5, b.w + 10, b.h + 10};
                    SDL_RenderDrawRect(ren, &g1);
                    SDL_RenderDrawRect(ren, &g2);
                }
            }
        } else if (phase == 0 && !playerRiichiDeclared && !hideSelfActionBtn) {
            std::string actBtnLabel = "";
            bool noVoid = !hasVoidTiles(playerHand, voidSuit.at(3));
            if (!justChiOrPeng && noVoid && (gameMode != 7 || seatKnocked[3]) && canSeatWin(playerHand, allow7)) actBtnLabel = "自摸胡！";
            else if (!(gameMode == 7 && seatKnocked[3])) {
                for (const auto& t : playerHand) {
                    if ((gameMode == 2 || gameMode == 4) && t.suit == voidSuit.at(3)) continue;
                    if (countTile(playerHand, t) == 4) { actBtnLabel = "暗杠！"; break; }
                }
                if (actBtnLabel.empty()) {
                    for (const auto& m : playerMelds) {
                        if (m.type == 1 && hasTileVal(playerHand, m.tiles.at(0).suit, m.tiles.at(0).val)) { actBtnLabel = "加杠！"; break; }
                    }
                }
            }
            if (!actBtnLabel.empty()) {
                SDL_Rect btnAct = {420, 462, 195, 44}, btnCancel = {645, 462, 165, 44};
                SDL_SetRenderDrawColor(ren, 185, 28, 28, 255); SDL_RenderFillRect(ren, &btnAct);
                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &btnAct);
                drawText(ren, fontBig, actBtnLabel, btnAct.x + 56, btnAct.y + 8, cWhite);

                SDL_SetRenderDrawColor(ren, 55, 65, 81, 255); SDL_RenderFillRect(ren, &btnCancel);
                SDL_SetRenderDrawColor(ren, 209, 213, 219, 255); SDL_RenderDrawRect(ren, &btnCancel);
                drawText(ren, fontBig, "取消 / 过", btnCancel.x + 32, btnCancel.y + 8, cWhite);

                if (selfBtnFocus == 0 || selfBtnFocus == 1) {
                    SDL_Rect glow = (selfBtnFocus == 0) ? btnAct : btnCancel;
                    SDL_SetRenderDrawColor(ren, 254, 240, 138, 255);
                    SDL_Rect g1 = {glow.x - 3, glow.y - 3, glow.w + 6, glow.h + 6};
                    SDL_Rect g2 = {glow.x - 5, glow.y - 5, glow.w + 10, glow.h + 10};
                    SDL_RenderDrawRect(ren, &g1);
                    SDL_RenderDrawRect(ren, &g2);
                }
            }
        }

        if (gHandAnim.active) {
            Uint32 el = SDL_GetTicks() - gHandAnim.startTick;
            Uint32 dur = (gHandAnim.mode == 1) ? 520 : (gPlaySpeedMode == 2 ? 650 : 1150);
            if (el >= dur) {
                gHandAnim.active = false;
            } else {
                bool isFemale = (gHandAnim.seat == 3)
                    ? (gPlayerGender == 1)
                    : (ais.at(gHandAnim.seat).charId == 0 || ais.at(gHandAnim.seat).charId == 3);
                SDL_Color skinCol = isFemale ? SDL_Color{255, 224, 206, 248} : SDL_Color{235, 198, 170, 248};
                SDL_Color sleeveCol = isFemale ? SDL_Color{153, 27, 45, 255} : SDL_Color{24, 34, 52, 255};
                SDL_Color shadeCol = isFemale ? SDL_Color{218, 168, 148, 255} : SDL_Color{188, 145, 115, 255};
                SDL_Color hiCol    = isFemale ? SDL_Color{255, 240, 230, 255} : SDL_Color{248, 216, 190, 255};
                auto drawBigVerticalHand = [&](int hx, int hy, int dir, bool grippingTile) {
                    int fLen = grippingTile ? 16 : 26;
                    int fOffsets[5] = {-24, -12, 0, 12, 23};
                    int fLens[5]    = {fLen - 8, fLen, fLen + 3, fLen - 1, fLen - 7};
                    if (dir > 0) {
                        for (int f = 0; f < 5; ++f) {
                            int fx = hx + fOffsets[f];
                            drawCapsuleV(fx, hy - 12 - fLens[f], hy + 10, (f == 0) ? 7 : 6, skinCol, shadeCol);
                            if (isFemale) drawCircle(ren, fx, hy - 11 - fLens[f], 3, {244, 114, 182, 255});
                        }
                        drawCapsuleH(hx - 18, hx + 18, hy + 16, 20, skinCol, shadeCol);
                        drawCapsuleH(hx - 10, hx + 10, hy + 13, 11, hiCol, hiCol);
                        drawCapsuleH(hx - 22, hx + 22, hy + 38, 5, isFemale ? SDL_Color{52, 211, 153, 255} : SDL_Color{236, 253, 245, 255}, {20, 120, 80, 255});
                        SDL_Rect sleeve = {hx - 32, hy + 43, 64, 46};
                        SDL_SetRenderDrawColor(ren, sleeveCol.r, sleeveCol.g, sleeveCol.b, 255); SDL_RenderFillRect(ren, &sleeve);
                        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &sleeve);
                    } else {
                        for (int f = 0; f < 5; ++f) {
                            int fx = hx + fOffsets[f];
                            drawCapsuleV(fx, hy - 10, hy + 12 + fLens[f], (f == 0) ? 7 : 6, skinCol, shadeCol);
                        }
                        drawCapsuleH(hx - 18, hx + 18, hy - 16, 20, skinCol, shadeCol);
                        drawCapsuleH(hx - 22, hx + 22, hy - 38, 5, {236, 253, 245, 255}, {20, 120, 80, 255});
                        SDL_Rect sleeve = {hx - 32, hy - 89, 64, 46};
                        SDL_SetRenderDrawColor(ren, sleeveCol.r, sleeveCol.g, sleeveCol.b, 255); SDL_RenderFillRect(ren, &sleeve);
                        SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &sleeve);
                    }
                };

                if (gHandAnim.mode == 1) {
                    int px = 640, py = 430;
                    int cardW = 64, cardH = 108;
                    if (el < 280) {
                        float t = el / 280.0f;
                        float ease = 1.0f - (1.0f - t) * (1.0f - t);
                        px = (int)(gHandAnim.startX + (640 - gHandAnim.startX) * ease);
                        py = (int)(gHandAnim.startY + (430 - gHandAnim.startY) * ease);
                        cardW = (int)(44 + 26 * ease);
                        cardH = (int)(62 + 54 * ease);
                    } else {
                        float t = (el - 280) / 240.0f;
                        float ease = t * t * (3.0f - 2.0f * t);
                        px = (int)(640 + (gLastSelectedCardX - 640) * ease);
                        py = (int)(430 + (545 - 430) * ease);
                        cardW = (int)(70 - 12 * ease);
                        cardH = (int)(116 - 11 * ease);
                    }
                    SDL_Rect peekCard = {px - cardW / 2, py - cardH / 2, cardW, cardH};
                    drawMahjongTile(ren, fontTileLg ? fontTileLg : fontBig, fontTileMd ? fontTileMd : fontSmall, gHandAnim.heldTile, peekCard, true, 0);
                    drawBigVerticalHand(px, py + cardH / 2 - 6, 1, true);
                } else {
                    // 1. 小手仅在前 260ms 在各自手牌边缘轻拨一下并立刻退回，绝不跟着牌飞出遮挡牌面
                    if (el < 260) {
                        float ht = std::sin((el / 260.0f) * 3.14159f);
                        if (gHandAnim.seat == 3 || gHandAnim.seat == 1) {
                            int dir = (gHandAnim.seat == 3) ? 1 : -1;
                            drawBigVerticalHand(gHandAnim.startX, gHandAnim.startY - (int)(26.0f * ht * dir), dir, false);
                        } else {
                            bool isLeftSeat = (gHandAnim.seat == 2);
                            int hx = gHandAnim.startX + (int)(26.0f * ht * (isLeftSeat ? 1 : -1));
                            int hy = gHandAnim.startY;
                            int fLen = 24;
                            int fOffY[5] = {-21, -10, 0, 10, 20};
                            int fLens[5] = {fLen - 7, fLen, fLen + 3, fLen - 1, fLen - 6};
                            if (isLeftSeat) {
                                for (int f = 0; f < 5; ++f) drawCapsuleH(hx - 10, hx + 12 + fLens[f], hy + fOffY[f], (f == 0) ? 6 : 5, skinCol, shadeCol);
                                drawCapsuleV(hx - 16, hy - 16, hy + 16, 19, skinCol, shadeCol);
                                SDL_Rect sleeve = {hx - 82, hy - 28, 44, 56};
                                SDL_SetRenderDrawColor(ren, sleeveCol.r, sleeveCol.g, sleeveCol.b, 255); SDL_RenderFillRect(ren, &sleeve);
                                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &sleeve);
                            } else {
                                for (int f = 0; f < 5; ++f) drawCapsuleH(hx - 12 - fLens[f], hx + 10, hy + fOffY[f], (f == 0) ? 6 : 5, skinCol, shadeCol);
                                drawCapsuleV(hx + 16, hy - 16, hy + 16, 19, skinCol, shadeCol);
                                SDL_Rect sleeve = {hx + 38, hy - 28, 44, 56};
                                SDL_SetRenderDrawColor(ren, sleeveCol.r, sleeveCol.g, sleeveCol.b, 255); SDL_RenderFillRect(ren, &sleeve);
                                SDL_SetRenderDrawColor(ren, 251, 191, 36, 255); SDL_RenderDrawRect(ren, &sleeve);
                            }
                        }
                    }

                    // 2. 屏幕中央上方大牌悬停特写框（无手部遮挡，方便手机与长辈一眼看清打出的牌）
                    if (gHandAnim.hasHeldTile) {
                        int cx = 640, cy = 315;
                        int cw = 76, ch = 114;
                        if (el < 140) {
                            float p = el / 140.0f;
                            cx = (int)(gHandAnim.startX + (640 - gHandAnim.startX) * p);
                            cy = (int)(gHandAnim.startY + (315 - gHandAnim.startY) * p);
                            cw = (int)(44 + 32 * p);
                            ch = (int)(64 + 50 * p);
                        } else if (el > dur - 180) {
                            float p = (el - (dur - 180)) / 180.0f;
                            cx = (int)(640 + (gHandAnim.targetX - 640) * p);
                            cy = (int)(315 + (gHandAnim.targetY - 315) * p);
                            cw = (int)(76 - 44 * p);
                            ch = (int)(114 - 78 * p);
                        }

                        if (el >= 110 && el <= dur - 140) {
                            SDL_Rect spotlight = {cx - 56, cy - 72, 112, 166};
                            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                            SDL_SetRenderDrawColor(ren, 16, 24, 38, 215);
                            SDL_RenderFillRect(ren, &spotlight);
                            SDL_SetRenderDrawColor(ren, 251, 191, 36, 255);
                            SDL_RenderDrawRect(ren, &spotlight);
                            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

                            std::string whoOut = (gHandAnim.seat == 3) ? "你打出" : ((gHandAnim.seat == 0) ? "下家打出" : ((gHandAnim.seat == 1) ? "对家打出" : "上家打出"));
                            TTF_Font* sf = fontTag ? fontTag : fontSmall;
                            int ww = 0, wh = 0; TTF_SizeUTF8(sf, whoOut.c_str(), &ww, &wh); ww /= 2; wh /= 2;
                            drawText(ren, sf, whoOut, cx - ww / 2, spotlight.y + 4, cCyan);

                            int lw = 0, lh = 0; TTF_SizeUTF8(fontSmall, gHandAnim.heldTile.label.c_str(), &lw, &lh); lw /= 2; lh /= 2;
                            drawText(ren, fontSmall, gHandAnim.heldTile.label, cx - lw / 2, spotlight.y + spotlight.h - 24, cGold);
                        }

                        SDL_Rect bigCard = {cx - cw / 2, cy - ch / 2 + 2, cw, ch};
                        drawMahjongTile(ren, fontTileLg ? fontTileLg : fontBig, fontTileMd ? fontTileMd : fontSmall, gHandAnim.heldTile, bigCard, true, 0);
                    }
                }
            }
        }
        SDL_RenderPresent(ren);
    }

    for (auto& kv : gBakedTiles) if (kv.second) SDL_DestroyTexture(kv.second);
    gBakedTiles.clear();
    gTextCache.clear();

    if (texQrGithub) { SDL_DestroyTexture(texQrGithub); texQrGithub = nullptr; }
    for (auto* t : aiNormal) if (t) SDL_DestroyTexture(t);
    for (auto* t : aiWin)    if (t) SDL_DestroyTexture(t);
    for (auto* t : aiLose)   if (t) SDL_DestroyTexture(t);

    Mix_HaltChannel(-1);
    Mix_HaltMusic();
    for (auto* m : gBgmList) if (m) Mix_FreeMusic(m);
    gBgmList.clear();
    if (gSfxPlay)  Mix_FreeChunk(gSfxPlay);
    if (gSfxChi)   Mix_FreeChunk(gSfxChi);
    if (gSfxPeng)  Mix_FreeChunk(gSfxPeng);
    if (gSfxGang)  Mix_FreeChunk(gSfxGang);
    if (gSfxHu)    Mix_FreeChunk(gSfxHu);
    if (gSfxTaunt)  Mix_FreeChunk(gSfxTaunt);
    if (gSfxRiichi) Mix_FreeChunk(gSfxRiichi);
    if (gSfxKnock)  Mix_FreeChunk(gSfxKnock);
    if (gSfxBuhua)  Mix_FreeChunk(gSfxBuhua);
    for (auto& ai : ais) {
        for (auto* c : ai.lineVoices) if (c) Mix_FreeChunk(c);
        if (ai.huVoice)   Mix_FreeChunk(ai.huVoice);
        if (ai.loseVoice) Mix_FreeChunk(ai.loseVoice);
        if (ai.chiVoice)   Mix_FreeChunk(ai.chiVoice);
        if (ai.pengVoice)  Mix_FreeChunk(ai.pengVoice);
        if (ai.gangVoice)  Mix_FreeChunk(ai.gangVoice);
        if (ai.knockVoice) Mix_FreeChunk(ai.knockVoice);
        for (int s = 0; s < 4; ++s)
            for (int v = 1; v <= 9; ++v)
                if (ai.tileVoices[s][v]) Mix_FreeChunk(ai.tileVoices[s][v]);
    }

    if (fontTitle)  TTF_CloseFont(fontTitle);
    if (fontBig)    TTF_CloseFont(fontBig);
    if (fontSmall)  TTF_CloseFont(fontSmall);
    if (fontTag)    TTF_CloseFont(fontTag);
    if (fontCompassSm) TTF_CloseFont(fontCompassSm);
    if (fontTileLg) TTF_CloseFont(fontTileLg);
    if (fontTileMd) TTF_CloseFont(fontTileMd);
    if (gFallbackBig) TTF_CloseFont(gFallbackBig);
    if (gFallbackSmall) TTF_CloseFont(gFallbackSmall);
    if (gFallbackTag) TTF_CloseFont(gFallbackTag);

    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);

    saveVolumeConfig();
    if (fLog) fclose(fLog);
    Mix_CloseAudio();
    IMG_Quit();
    TTF_Quit();
    SDL_Quit();
#ifdef __SWITCH__
    romfsExit();
#endif
    return 0;
}

