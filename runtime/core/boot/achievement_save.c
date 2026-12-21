// Read-only results from FAST Fusion 1.4. A save has a best rank per cup, but no history of the three
// race positions. In particular, it can't tell us whether the player won a cup with three firsts.
#include "achievement_save.h"
#include "cJSON.h"

#include <math.h>
#include <string.h>

static const char tracks[][3] = {
    "02", "01", "03", "04", "06", "05", "07", "08", "09", "10", "12", "11", "13", "14", "15"
};

int achievement_track(const char *filename) {
    if (filename)
        for (int i = 0; i < 15; ++i)
            if (!strcmp(filename, tracks[i])) return i;
    return -1;
}

static float benchmark[3][15];

// The initializers of gTimeAttackArray in levelInfos.vm, read once from the player's scripts.vma.
// Each filename is followed by three float constants in league order. Check the filename reference
// and the instructions before using any of the times.
void achievement_benchmarks(const void *scripts, size_t len) {
    if (!scripts || len < 0x12de00) return;
    const uint8_t *base = scripts;
    float times[3][15] = {0};
    for (int i = 0; i < 15; ++i) {
        size_t row = 0x12cd33 + i * 82;
        uint32_t offset;
        memcpy(&offset, base + row + 3, sizeof offset);
        if (memcmp(base + row, "\x21\x03\x00", 3) || offset > len - row - 5) return;
        const char *name = (const char *)base + row + offset + 2;
        if (name[2]) return;
        int track = achievement_track(name);
        if (track < 0 || times[0][track]) return;
        for (int league = 0; league < 3; ++league) {
            const uint8_t *op = base + row + 19 + 21 * league;
            if (memcmp(op, "\x26\x02\x00", 3)) return;
            float value;
            memcpy(&value, op + 3, sizeof value);
            if (!(value > 0 && value < 3600)) return;
            times[league][track] = value;
        }
    }
    memcpy(benchmark, times, sizeof times);
}

static const cJSON *field(const cJSON *obj, const char *key) {
    return cJSON_GetObjectItemCaseSensitive(obj, key);
}

static int number(const cJSON *obj, const char *key) {
    const cJSON *value = field(obj, key);
    return cJSON_IsNumber(value) && value->valuedouble == value->valueint ? value->valueint : -2;
}

static float best(const cJSON *time) {
    double value = cJSON_GetNumberValue(field(time, "best"));
    return value > 0 && isfinite(value) ? (float)value : 0;
}

static void read_tracks(AchievementSave *out, int league, const cJSON *cup) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, field(cup, "trackSaveInfo")) {
        int track = achievement_track(cJSON_GetStringValue(field(entry, "filename")));
        if (track < 0) continue;
        uint16_t bit = (uint16_t)(1u << track);
        int hero = number(field(entry, "heroResult"), "bestRank") == 1;
        int championship = best(field(entry, "championshipTime")) > 0;
        // mainMenu::calcTimeAttackProgress indexes BOTH arrays by league, and counts a tie.
        float time = best(cJSON_GetArrayItem(field(entry, "timeAttackResult"), league));
        if (time > 0 && time <= benchmark[league][track]) out->dev_beaten[league] |= bit;
        if (hero) out->hero_wins |= bit;
        if (championship) out->championship = 1;
        if (hero || championship || time > 0 || number(entry, "hasBeenPlayed") == 1) out->raced |= bit;
    }
}

static void read_vehicles(AchievementSave *out, const cJSON *vehicles) {
    // For each base machine, bits for donors giving A+ or A++. The grade is directional:
    // sVehicleStats::getFusionRating takes the sum of the three positive stat gains over the base,
    // then mainMenu::createFuseRating assigns A+ or better if smoothstep(.024, .9, sum) * 5 >= 3.
    static const uint16_t high_grade[15] = {
        0, 0, 0x8, 0, 0x410d, 0x104, 0, 0x4104, 0x8, 0x450d, 0, 0x100, 0, 0x100, 0
    };
    const cJSON *car;
    cJSON_ArrayForEach(car, vehicles) {
        int a = number(car, "carNum"), b = number(car, "carNumFusion");
        // Dismantling clears currentlyOwned but leaves bought and the pair in the fusion history.
        if (a < 0 || a >= 15 || number(car, "bought") != 1) continue;
        if (b == -1) {
            out->vehicles |= (uint16_t)(1u << a);
        } else if (b >= 0 && b < 15 && a != b) {
            int pair = a * 15 + b;
            out->fusions[pair / 64] |= UINT64_C(1) << (pair % 64);
            if (high_grade[a] & (1u << b)) out->fusion_a_plus = 1;
        }
    }
}

int achievement_save(const void *bytes, size_t len, AchievementSave *out) {
    static const char header[] = "sSavedata";
    const char *data = bytes;
    if (!out || !data || len <= sizeof header || memcmp(data, header, sizeof header) || data[len - 1]) return 0;
    const char *end;
    cJSON *root = cJSON_ParseWithLengthOpts(data + sizeof header, len - sizeof header, &end, 1);
    if (!root) return 0;
    const cJSON *leagues = field(root, "leagues");
    if (end != data + len - 1 || number(root, "version") != 1 || !cJSON_IsArray(leagues)
        || cJSON_GetArraySize(leagues) != 3) {
        cJSON_Delete(root);
        return 0;
    }

    *out = (AchievementSave){0};
    int coins = number(root, "coins");
    if (coins > 0) out->coins = coins;
    for (int league = 0; league < 3; ++league) {
        const cJSON *cup, *cups = field(cJSON_GetArrayItem(leagues, league), "cupSaveInfo");
        cJSON_ArrayForEach(cup, cups) {
            static const char *const names[] = {"Mercium", "Indigon", "Argium", "Iridigon", "Carbium"};
            const char *name = cJSON_GetStringValue(field(cup, "name"));
            int rank = number(cup, "bestRank");
            if (name && rank >= 1 && rank <= 10) {
                for (int i = 0; i < 5; ++i) {
                    if (strcmp(name, names[i])) continue;
                    out->championship = 1;
                    if (rank == 1) out->cups[league] |= (uint16_t)(1u << i);
                    break;
                }
            }
            read_tracks(out, league, cup);
        }
    }
    read_vehicles(out, field(root, "vehicleSaveInfo"));
    uint64_t songs = 0;
    const cJSON *song;
    cJSON_ArrayForEach(song, field(root, "songsBought")) {
        int index = number(song, "index");
        if (index < 0 || index >= TRACK_SONG_COUNT) continue;
        uint64_t bit = UINT64_C(1) << index;
        if (!(songs & bit)) ++out->songs;
        songs |= bit;
    }
    cJSON_Delete(root);
    return 1;
}
