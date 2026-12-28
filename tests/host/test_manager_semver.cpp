// SPDX-License-Identifier: GPL-3.0-or-later
// X1: comparar versiones y decidir si se actualiza.
#include "src/common/semver.h"
#include <stdio.h>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static int Cmp(const char* a, const char* b) {
    SemVer x, y;
    if (!SemVer_Parse(a, x) || !SemVer_Parse(b, y)) return -99;
    const int c = SemVer_Compare(x, y);
    if (SemVer_Compare(y, x) != -c) return -98;
    return c;
}
static bool Bad(const char* s) { SemVer v; return !SemVer_Parse(s, v); }

int main() {
    // El orden de semver.org, cada uno contra todos.
    static const char* const kOrder[] = {
        "5.2.9", "5.3.0", "6.0.0-alpha", "6.0.0-alpha.1", "6.0.0-alpha.beta", "6.0.0-beta", "6.0.0-beta.2",
        "6.0.0-beta.11", "6.0.0-rc.1", "6.0.0", "6.0.1", "6.0.10", "6.1.0-beta.1", "6.1.0", "10.0.0"
    };
    const int n = sizeof(kOrder) / sizeof(kOrder[0]);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) CHECK(Cmp(kOrder[i], kOrder[j]) == (i < j ? -1 : i > j ? 1 : 0));
    CHECK(Cmp("v6.0.0", "6.0.0+20261226") == 0 && Cmp("6.0", "6.0.0") == 0 && Cmp(" 6.0.0\r\n", "6.0.0") == 0);
    CHECK(Bad("") && Bad(NULL) && Bad("6") && Bad("6.") && Bad("6.0.0.1") && Bad("6.0.0-") && Bad("6.0.x"));
    CHECK(Bad("6.0.0-be ta") && Bad("6.0.0 beta") && Bad("6.0.0-be/ta") && Bad("99999.0.0") && Bad("-1.0.0"));
    CHECK(Bad("6.0.0-0123456789012345678901234567890123"));

    CHECK(BuildId_Compare("20261226-0737+545811ff", "20261225-1742+dae9810c") == 1);
    CHECK(BuildId_Compare("20261225-1742+dae9810c", "20261225-1742+ffffffff") == 0);
    CHECK(BuildId_Compare("dev", "20261225-1742+dae9810c") == 0 && BuildId_Compare(NULL, "") == 0);

    const char* b1 = "20261226-0737+545811ff";
    const char* b2 = "20270101-0000+00000000";
    CHECK(Update_Decide("5.3.0", b1, "6.0.0", b2, "4.1.0", UPD_CHANNEL_STABLE) == UPD_NEWER);
    // La 6.0 nunca baja sola a la publicada de hoy.
    CHECK(Update_Decide("6.0.0", b1, "5.3.0", b2, "", UPD_CHANNEL_STABLE) == UPD_OLDER);
    CHECK(Update_Decide("6.0.0", b1, "5.3.0", b2, "", UPD_CHANNEL_TEST) == UPD_OLDER);
    CHECK(Update_Decide("6.0.0", b1, "6.0.0-beta.2", b2, "", UPD_CHANNEL_TEST) == UPD_OLDER);
    CHECK(Update_Decide("6.0.0", b1, "6.0.0", b1, "", UPD_CHANNEL_STABLE) == UPD_SAME);
    CHECK(Update_Decide("6.0.0", b1, "6.0.0", b2, "", UPD_CHANNEL_STABLE) == UPD_NEWER);   // revision posterior
    CHECK(Update_Decide("6.0.0", b2, "6.0.0", b1, "", UPD_CHANNEL_STABLE) == UPD_OLDER);   // y no al reves
    CHECK(Update_Decide("6.0.0", b1, "6.1.0-beta.1", b2, "", UPD_CHANNEL_STABLE) == UPD_CHANNEL_OFF);
    CHECK(Update_Decide("6.0.0", b1, "6.1.0-beta.1", b2, "", UPD_CHANNEL_TEST) == UPD_NEWER);
    CHECK(Update_Decide("6.1.0-beta.1", b1, "6.1.0", b2, "", UPD_CHANNEL_STABLE) == UPD_NEWER);
    CHECK(Update_Decide("4.0.0", b1, "6.0.0", b2, "4.1.0", UPD_CHANNEL_STABLE) == UPD_TOO_OLD);
    CHECK(Update_Decide("4.1.0", b1, "6.0.0", b2, "4.1.0", UPD_CHANNEL_STABLE) == UPD_NEWER);
    CHECK(Update_Decide("6.0.0", b1, "ultima", b2, "", UPD_CHANNEL_STABLE) == UPD_INVALID);
    CHECK(Update_Decide("6.0.0", b1, "6.1.0", b2, "x", UPD_CHANNEL_STABLE) == UPD_INVALID);

    ReleaseTags t;
    ReleaseTags_Parse(
        "<link rel=\"alternate\" href=\"https://github.com/a/b/releases/tag/v6.1.0-beta.1\"/>"
        "<id>x</id><a href=\"/a/b/releases/tag/v5.3.0\">v5.3.0</a>&lt;a href=&quot;/a/b/releases/tag/v5.3.0&quot;&gt;"
        "<link href=\"https://github.com/a/b/releases/tag/nightly\"/><link href='/a/b/releases/tag/v6.0.0'/>"
        "<link href=\"/releases/tag/", t);
    CHECK(t.count == 3 && strcmp(t.tag[0], "v6.1.0-beta.1") == 0 && strcmp(t.tag[2], "v6.0.0") == 0);
    CHECK(ReleaseTags_Best(t, UPD_CHANNEL_STABLE) == 2 && ReleaseTags_Best(t, UPD_CHANNEL_TEST) == 0);
    ReleaseTags_Parse("", t);
    CHECK(t.count == 0 && ReleaseTags_Best(t, UPD_CHANNEL_TEST) == -1);

    printf("test_manager_semver: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
