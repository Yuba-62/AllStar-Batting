#include "Pitch/PitchCatalog.h"

#include <algorithm>
#include <iterator>
#include <cstring>

namespace PitchCatalog
{
    const char* GetJapanesePlayerName(const char* playerName)
    {
        if (playerName == nullptr) { return "不明"; }
        if (std::strcmp(playerName, "DARVISH YU") == 0) { return "ダルビッシュ有"; }
        if (std::strcmp(playerName, "OHTANI SHOHEI") == 0) { return "大谷翔平"; }
        if (std::strcmp(playerName, "YAMAMOTO YOSHINOBU") == 0) { return "山本由伸"; }
        if (std::strcmp(playerName, "SASAKI ROKI") == 0) { return "佐々木朗希"; }
        if (std::strcmp(playerName, "SENGA KODAI") == 0) { return "千賀滉大"; }
        if (std::strcmp(playerName, "SUGANO TOMOYUKI") == 0) { return "菅野智之"; }
        if (std::strcmp(playerName, "TANAKA MASAHIRO") == 0) { return "田中将大"; }
        if (std::strcmp(playerName, "FUJINAMI SHINTARO") == 0) { return "藤浪晋太郎"; }
        if (std::strcmp(playerName, "MAEDA KENTA") == 0) { return "前田健太"; }
        if (std::strcmp(playerName, "FUJIKAWA KYUJI") == 0) { return "藤川球児"; }
        if (std::strcmp(playerName, "RA KNUCKLE") == 0) { return "R.A.ディッキー"; }
        if (std::strcmp(playerName, "TAKAHASHI REI") == 0) { return "高橋礼"; }
        if (std::strcmp(playerName, "NOMO HIDEO") == 0) { return "野茂英雄"; }
        if (std::strcmp(playerName, "MATUZAKA DAISUKE") == 0) { return "松坂大輔"; }
        if (std::strcmp(playerName, "SASAKI KAZUHIRO") == 0) { return "佐々木主浩"; }
        if (std::strcmp(playerName, "KURODA HIROKI") == 0) { return "黒田博樹"; }
        if (std::strcmp(playerName, "ITOU TOMOHITO") == 0) { return "伊藤智仁"; }
        if (std::strcmp(playerName, "UEHARA KOUJI") == 0) { return "上原浩治"; }
        if (std::strcmp(playerName, "SAFATE") == 0) { return "サファテ"; }
        if (std::strcmp(playerName, "FAST HIKAKU") == 0) { return "ストレート比較"; }
        if (std::strcmp(playerName, "SR HIKAKU") == 0) { return "スライダー比較"; }
        if (std::strcmp(playerName, "IMANAGA SHOTA") == 0) { return "今永昇太"; }
        if (std::strcmp(playerName, "KIKUCHI YUSEI") == 0) { return "菊池雄星"; }
        if (std::strcmp(playerName, "YAMAMOTO MASA") == 0) { return "山本昌"; }
        if (std::strcmp(playerName, "TYAPMAN") == 0) { return "チャップマン"; }
        if (std::strcmp(playerName, "MOINERO") == 0) { return "モイネロ"; }
        if (std::strcmp(playerName, "ORIGINAL1") == 0) { return "ゲームオリジナル選手１"; }
        if (std::strcmp(playerName, "ORIGINAL2") == 0) { return "ゲームオリジナル選手２"; }
        return playerName;
    }

    namespace
    {
        // { 初速, 終速, 回転数, 回転軸, 回転効率, Cd微調整 }

        // 大谷翔平
        constexpr PitchSetting OHTANI_PITCHES[] = {
            { "FAST",    { 165.0f, 151.2f, 2218.0f, 236.5f, 0.76f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.75f, 0.64f },
            { "SWEEPER", { 145.5f, 133.3f, 2492.0f,  21.6f, 0.50f, 0.045f }, 1.00f, 0.72f, 0.36f, 1.70f, 0.78f },
            { "CURVE",   { 137.1f, 126.6f, 2483.0f,  50.1f, 0.80f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.77f, 0.62f },
            { "FORK",    { 155.6f, 142.0f, 1274.0f, 211.9f, 0.65f, 0.052f }, 1.00f, 0.72f, 0.36f, 1.79f, 0.58f },
            { "SINKER",  { 162.7f, 149.7f, 1974.0f, 226.1f, 0.80f, 0.052f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.64f },
            { "CUTTER",  { 158.8f, 148.0f, 2378.0f, 285.3f, 0.30f, 0.052f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.66f },
        };
        constexpr float OHTANI_WEIGHTS[] = { 38.0f, 22.0f, 8.0f, 20.0f, 7.0f, 5.0f };

        // 山本由伸
        constexpr PitchSetting YAMAMOTO_PITCHES[] = {
            { "FAST",    { 159.0f, 145.5f, 2207.0f, 235.0f, 0.91f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.64f, 0.39f },
            { "FORK",    { 151.9f, 139.7f, 1424.0f, 213.3f, 0.78f, 0.045f }, 1.00f, 0.75f, 0.00f, 1.64f, 0.39f },
            { "CURVE",   { 131.3f, 120.8f, 2772.0f,  56.2f, 0.95f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.68f, 0.36f },
            { "CUTTER",  { 153.2f, 142.8f, 2445.0f, 271.0f, 0.45f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.39f },
            { "TWOSEAM", { 158.0f, 145.5f, 2250.0f, 238.6f, 0.87f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.40f },
            { "SLIDER",  { 144.5f, 134.4f, 2781.0f,   8.4f, 0.38f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.40f },
        };
        constexpr float YAMAMOTO_WEIGHTS[] = { 35.0f, 25.0f, 18.0f, 12.0f, 7.0f, 3.0f };

        // 佐々木朗希
        constexpr PitchSetting SASAKI_PITCHES[] = {
            { "FAST",   { 165.0f, 151.1f, 2352.0f, 232.3f, 0.95f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.83f, 0.55f },
            { "FORK",   { 152.4f, 140.7f, 1100.0f, 204.0f, 0.82f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.55f },
            { "SLIDER", { 147.4f, 135.4f, 2460.0f,  28.6f, 0.27f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.82f, 0.52f },
        };
        constexpr float SASAKI_WEIGHTS[] = { 50.0f, 34.0f, 16.0f };

        // ダルビッシュ有
        constexpr PitchSetting DARVISH_PITCHES[] = {
            { "FAST",     { 159.2f, 148.4f, 2581.0f, 243.0f, 0.89f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.87f, 0.58f },
            { "SPLIT",    { 154.5f, 142.7f, 1646.0f, 243.4f, 0.74f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.87f, 0.58f },
            { "CURVE",    { 132.8f, 123.6f, 2569.0f,  53.6f, 0.78f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.89f, 0.55f },
            { "CUTTER",   { 155.3f, 144.4f, 2678.0f, 259.5f, 0.63f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.87f, 0.58f },
            { "SINKER",   { 158.8f, 144.3f, 2494.0f, 244.0f, 0.89f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.87f, 0.58f },
            { "SLIDER",   { 148.5f, 137.6f, 2787.0f, 356.5f, 0.32f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.61f },
            { "SWEEPER",  { 141.6f, 130.6f, 2791.0f,  35.7f, 0.54f, 0.045f }, 1.00f, 0.72f, 0.36f, 1.70f, 0.78f },
            { "CHANGE",   { 148.7f, 138.5f, 1234.0f, 243.1f, 0.53f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.87f, 0.58f },
            { "S-CURVE",  { 110.4f, 101.9f, 2443.0f,  59.7f, 0.76f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.90f, 0.55f },
        };
        constexpr float DARVISH_WEIGHTS[] = { 16.0f, 10.0f, 16.0f, 11.0f, 20.0f, 14.0f, 10.0f, 1.0f, 2.0f };

        // 千賀
        constexpr PitchSetting SENGA_PITCHES[] = {
            { "FAST",    { 164.0f, 149.9f, 2283.0f, 234.0f, 0.89f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.82f, 0.42f },
            { "FORK",    { 141.9f, 132.4f, 1118.0f, 199.2f, 0.61f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.42f },
            { "SWEEPER", { 141.3f, 130.0f, 2578.0f,  50.7f, 0.39f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.46f },
            { "CUTTER",  { 154.3f, 141.7f, 2498.0f, 252.2f, 0.54f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.82f, 0.42f },
            { "SINKER",  { 151.6f, 139.6f, 2210.0f, 223.0f, 0.86f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.82f, 0.42f },
        };
        constexpr float SENGA_WEIGHTS[] = { 31.0f, 29.0f, 8.0f, 20.0f, 12.0f };

        // 菅野智之
        constexpr PitchSetting SUGANO_PITCHES[] = {
            { "FAST",     { 156.0f, 143.1f, 2394.0f, 241.0f, 0.87f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.80f, 0.50f },
            { "FORK",     { 145.5f, 133.2f, 1590.0f, 233.5f, 0.78f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.79f, 0.50f },
            { "CURVE",    { 134.4f, 125.5f, 2674.0f,  42.7f, 0.69f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.82f, 0.47f },
            { "CUTTER",   { 148.4f, 135.5f, 2471.0f, 274.2f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.50f },
            { "ONE-SEAM", { 154.0f, 140.0f, 2280.0f, 240.5f, 0.83f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.79f, 0.50f },
            { "SLIDER",   { 142.9f, 134.5f, 2600.0f, 351.0f, 0.26f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.78f, 0.50f },
        };
        constexpr float SUGANO_WEIGHTS[] = { 19.0f, 23.0f, 10.0f, 12.0f, 16.0f, 20.0f };

        // 田中将大
        constexpr PitchSetting TANAKA_PITCHES[] = {
            { "FAST",   { 158.0f, 145.0f, 2206.0f, 248.8f, 0.88f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.77f, 0.61f },
            { "SPLIT",  { 146.5f, 136.0f, 1574.0f, 198.6f, 0.77f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.76f, 0.61f },
            { "CURVE",  { 132.9f, 123.1f, 2068.0f,  45.8f, 0.55f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.79f, 0.58f },
            { "CUTTER", { 149.3f, 139.4f, 2216.0f, 290.5f, 0.48f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.77f, 0.61f },
            { "SINKER", { 155.3f, 143.7f, 1991.0f, 214.4f, 0.92f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.77f, 0.62f },
            { "SLIDER", { 144.2f, 134.1f, 2029.0f, 339.0f, 0.28f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.64f },
        };
        constexpr float TANAKA_WEIGHTS[] = { 36.0f, 20.0f, 4.0f, 11.0f, 7.0f, 22.0f };

        // 藤浪晋太郎
        constexpr PitchSetting FUJINAMI_PITCHES[] = {
            { "FAST",   { 165.1f, 150.4f, 2014.0f, 226.1f, 0.97f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.79f, 0.61f },
            { "FORK",   { 155.5f, 142.5f, 1181.0f, 210.2f, 0.87f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.78f, 0.61f },
            { "SLIDER", { 139.0f, 127.6f, 2059.0f,  31.8f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.64f },
            // 新球種
            { "CUTTER",   { 149.5f, 138.5f, 2041.0f, 335.4f, 0.15f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.79f, 0.61f },
        };
        constexpr float FUJINAMI_WEIGHTS[] = { 58.0f, 20.0f, 6.0f, 16.0f };

        // 前田健太
        constexpr PitchSetting MAEDA_PITCHES[] = {
            { "FAST",     { 154.0f, 141.4f, 2277.0f, 232.5f, 0.89f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.73f, 0.59f },
            { "CHANGEUP", { 141.6f, 131.3f, 1488.0f, 210.1f, 0.86f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.73f, 0.59f },
            { "CURVE",    { 134.4f, 126.7f, 2595.0f,  47.9f, 0.60f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.56f },
            { "SINKER",   { 151.9f, 138.5f, 2207.0f, 232.8f, 0.81f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.73f, 0.59f },
            { "SLIDER",   { 142.1f, 130.0f, 2503.0f, 325.6f, 0.18f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.72f, 0.60f },
        };
        constexpr float MAEDA_WEIGHTS[] = { 27.0f, 33.0f, 3.0f, 9.0f, 28.0f };

        // 藤川球児
        constexpr PitchSetting FUJIKAWA_PITCHES[] = {
            { "FAST", { 156.0f, 143.5f, 2700.0f, 265.0f, 0.98f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.85f, 0.52f },
            { "FORK", { 136.0f, 125.1f, 1000.0f, 190.0f, 0.79f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.83f, 0.52f },
        };
        constexpr float FUJIKAWA_WEIGHTS[] = { 78.0f, 22.0f };

        // R.A.ディッキー（ナックルボーラー）
        constexpr PitchSetting RA_PITCHES[] = {
            { "FAST",    { 144.4f, 127.3f, 1813.0f, 215.8f, 0.95f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.83f, 0.73f },
            { "F-KNUCK", { 133.6f, 119.0f,  150.0f,   0.0f, 0.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.73f },
            { "S-KNUCK", { 104.6f,  93.3f,   55.0f,  90.0f, 0.90f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.70f },
        };
        constexpr float RA_WEIGHTS[] = { 17.0f, 43.0f, 40.0f };

        // 野茂英雄
        constexpr PitchSetting NOMO_PITCHES[] = {
            { "FAST",   { 152.9f, 140.1f, 2250.0f, 268.3f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.95f, 0.15f },
            { "FORK",   { 135.3f, 126.2f,  800.0f, 180.0f, 0.95f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.95f, 0.15f },
            { "SLIDER", { 125.4f, 116.3f, 2400.0f, 236.2f, 0.33f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.90f, 0.20f },
        };
        constexpr float NOMO_WEIGHTS[] = { 52.0f, 34.0f, 14.0f };

        // 松坂大輔
        constexpr PitchSetting MATUZAKA_PITCHES[] = {
            { "FAST",    { 156.0f, 142.1f, 2460.0f, 260.0f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.85f, 0.15f },
            // 新球種
            { "SINKER",  { 154.0f, 140.4f, 2150.0f, 214.4f, 0.86f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.85f, 0.20f },
            { "SLIDER",  { 139.4f, 125.9f, 2400.0f, 353.6f, 0.33f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.85f, 0.20f },
            { "CUTTER",  { 152.6f, 139.9f, 2400.0f, 282.6f, 0.46f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.20f },
            { "FORK",    { 140.0f, 130.7f, 1350.0f, 200.6f, 0.85f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.85f, 0.15f },
        };
        constexpr float MATUZAKA_WEIGHTS[] = { 35.0f, 23.0f, 17.0f, 18.0f, 7.0f };

        // 佐々木主浩
        constexpr PitchSetting KAZUHIRO_PITCHES[] = {
            { "FAST", { 154.0f, 141.0f, 2250.0f, 235.0f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.90f, 0.15f },
            { "FORK", { 135.0f, 124.7f,  690.0f, 180.0f, 0.95f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.90f, 0.15f },
        };
        constexpr float KAZUHIRO_WEIGHTS[] = { 78.0f, 22.0f };

        // 黒田博樹
        constexpr PitchSetting KURODA_PITCHES[] = {
            { "SINKER",   { 157.1f, 141.5f, 2150.0f, 213.1f, 0.86f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.80f, 0.60f },
            { "CUTTER",   { 150.3f, 139.1f, 2400.0f, 277.3f, 0.46f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.60f },
            { "FORK",     { 146.3f, 137.5f, 1350.0f, 203.1f, 0.85f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.60f },
            { "FAST",     { 156.6f, 142.8f, 2250.0f, 243.4f, 0.92f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.60f },
            { "SLIDER",   { 143.9f, 132.8f, 2400.0f, 295.6f, 0.33f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.60f },
        };
        constexpr float KURODA_WEIGHTS[] = { 38.0f, 1.0f, 29.0f, 9.0f, 23.0f };

        // 伊藤智仁
        constexpr PitchSetting ITOU_PITCHES[] = {
            { "FAST",   { 153.0f, 140.1f, 2250.0f, 235.0f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.75f, 0.45f },
            { "SLIDER", { 143.0f, 132.0f, 2550.0f,   0.0f, 0.52f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.45f },
        };
        constexpr float ITOU_WEIGHTS[] = { 78.0f, 22.0f };

        // 上原浩治
        constexpr PitchSetting UEHARA_PITCHES[] = {
            { "FAST",     { 148.0f, 135.2f, 2383.0f, 247.1f, 1.00f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.80f, 0.55f },
            { "FORK",     { 137.8f, 124.6f, 1679.0f, 215.5f, 0.92f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.55f }, // 大きく落ちる
            { "SLIDER",   { 142.7f, 132.1f, 2037.0f, 283.2f, 0.33f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.55f },
        };
        constexpr float UEHARA_WEIGHTS[] = { 60.0f, 30.0f, 10.0f };

        // サファテ
        constexpr PitchSetting SAFATE_PITCHES[] = {
            { "FAST",   { 160.1f, 143.5f, 2250.0f, 264.6f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 2.05f, 0.15f },
            { "FORK",   { 141.0f, 130.2f, 1350.0f, 215.0f, 0.85f, 0.038f }, 1.00f, 0.72f, 0.36f, 2.05f, 0.15f },
            { "CURVE",  { 135.7f, 124.5f, 2500.0f,  45.7f, 0.76f, 0.038f }, 1.00f, 0.72f, 0.36f, 2.05f, 0.15f },
        };
        constexpr float SAFATE_WEIGHTS[] = { 68.0f, 22.0f, 10.0f };

        // 高橋礼（アンダースロー）
        constexpr PitchSetting TAKAHASHI_PITCHES[] = {
            { "FAST",   { 146.0f, 133.7f, 2150.0f, 180.0f, 0.69f, 0.030f }, 0.96f, 0.95f, 0.84f, 0.30f, 0.60f },
            { "SINKER", { 124.0f, 114.3f, 1900.0f, 120.0f, 0.73f, 0.038f }, 1.00f, 0.72f, 0.36f, 0.30f, 0.60f },
            { "SLIDER", { 121.0f, 111.7f, 2500.0f, 335.0f, 0.49f, 0.038f }, 1.00f, 0.72f, 0.36f, 0.30f, 0.60f },
            { "CURVE",  { 101.0f,  93.3f, 2500.0f,  50.0f, 0.76f, 0.038f }, 1.00f, 0.72f, 0.36f, 0.30f, 0.60f },
        };
        constexpr float TAKAHASHI_WEIGHTS[] = { 60.0f, 16.0f, 16.0f, 8.0f };

        // 今永昇太
        constexpr PitchSetting IMANAGA_PITCHES[] = {
            { "FAST",    { 154.8f, 139.9f, 2442.0f, 237.5f, 0.99f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.64f, 0.38f },
            { "FORK",    { 138.4f, 127.9f, 1119.0f, 221.3f, 0.92f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.38f },
            { "SWEEPER", { 137.3f, 127.2f, 2512.0f,  17.8f, 0.29f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.63f, 0.40f },
            { "CUTTER",  { 149.5f, 135.8f, 2387.0f, 249.4f, 0.70f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.39f },
            { "SINKER",  { 152.7f, 138.2f, 1867.0f, 226.9f, 0.89f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.39f },
        };
        constexpr float IMANAGA_WEIGHTS[] = { 48.0f, 32.0f, 17.0f, 2.0f, 1.0f };

        // 菊池雄星
        constexpr PitchSetting KIKUCHI_PITCHES[] = {
            { "FAST",   { 159.0f, 145.4f, 2339.0f, 227.4f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.74f, 0.60f },
            { "CHANGE", { 149.5f, 137.2f, 1708.0f, 231.8f, 0.84f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.74f, 0.60f },
            { "CURVE",  { 141.8f, 133.5f, 2534.0f,  36.2f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.56f },
            { "SLIDER", { 151.6f, 142.5f, 2427.0f, 299.8f, 0.26f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.74f, 0.61f },
        };
        constexpr float KIKUCHI_WEIGHTS[] = { 35.0f, 12.0f, 17.0f, 36.0f };

        // 山本昌
        constexpr PitchSetting MASA_PITCHES[] = {
            { "FAST",    { 143.0f, 131.0f, 3210.0f, 270.0f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.80f, 0.50f },
            { "SINKER",  { 130.0f, 119.9f, 1750.0f, 215.0f, 0.93f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.80f, 0.50f },
            { "SLIDER",  { 128.0f, 118.1f, 2400.0f, 340.0f, 0.33f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.50f },
            { "S-CURVE", { 105.0f,  96.9f, 2500.0f,  50.0f, 0.76f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.80f, 0.50f },
        };
        constexpr float MASA_WEIGHTS[] = { 47.0f, 26.0f, 17.0f, 10.0f };

        // チャップマン
        constexpr PitchSetting TYAPMAN_PITCHES[] = {
            { "FAST",   { 170.3f, 156.6f, 2448.0f, 251.6f, 0.90f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.85f, 0.65f },
            // 新球種
            { "SINKER", { 169.1f, 153.8f, 2434.0f, 256.3f, 0.88f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.65f },
            { "FORK",   { 154.0f, 144.0f, 1263.0f, 245.2f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.65f },
            { "SLIDER", { 151.3f, 140.2f, 2319.0f,  13.5f, 0.44f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.65f },
        };
        constexpr float TYAPMAN_WEIGHTS[] = { 40.0f, 34.0f, 11.0f, 15.0f };

        // モイネロ
        constexpr PitchSetting MOINERO_PITCHES[] = {
            { "FAST",    { 158.0f, 144.7f, 2283.0f, 239.8f, 0.92f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.88f, 0.20f },
            { "CHANGE",  { 143.0f, 131.9f, 1755.0f, 207.8f, 0.93f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.88f, 0.20f },
            { "SLIDER",  { 146.0f, 134.7f, 2491.0f, 338.7f, 0.33f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.88f, 0.30f },
            { "CURVE",   { 130.0f, 120.0f, 2746.0f,  60.1f, 0.76f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.88f, 0.20f },
        };
        constexpr float MOINERO_WEIGHTS[] = { 45.0f, 14.0f, 22.0f, 19.0f };

        // オリジナル選手１（回転数お化け）
        constexpr PitchSetting ORIGINAL1_PITCHES[] = {
           { "FAST",     { 160.0f, 148.0f, 10000.0f, 270.0f, 1.00f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.75f, 0.30f },
           { "SLIDER",   { 138.0f, 127.0f, 10000.0f,   5.0f, 1.00f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.75f, 0.38f },
           { "CUTTER",   { 144.0f, 132.0f, 6000.0f, 310.0f, 1.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "CURVE",    { 120.0f, 110.0f, 9000.0f,  75.0f, 1.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "T-SLIDER", { 136.0f, 124.0f, 9000.0f,  90.0f, 1.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "SINKER",   { 158.0f, 150.0f, 9000.0f, 210.0f, 1.00f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.75f, 0.30f },
        };
        // FAST、SLIDER、CUTTER、CURVE、T-SLIDER、SINKER の順。
        constexpr float ORIGINAL1_WEIGHTS[] = { 50.0f, 10.0f, 10.0f, 10.0f, 10.0f, 10.0f };

        // オリジナル選手２（調高速投手）
        constexpr PitchSetting ORIGINAL2_PITCHES[] = {
           { "FAST",     { 250.0f, 238.0f, 2800.0f, 270.0f, 1.00f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.75f, 0.30f },
           { "SLIDER",   { 200.0f, 188.0f, 2800.0f,   5.0f, 1.00f, 0.038f }, 0.72f, 1.00f, 0.58f, 1.75f, 0.38f },
           { "CUTTER",   { 220.0f, 208.0f, 2400.0f, 310.0f, 1.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "CURVE",    { 170.0f, 158.0f, 2900.0f,  75.0f, 1.00f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "FORK",     { 200.0f, 182.0f,  500.0f, 210.0f, 0.03f, 0.052f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.30f },
           { "SINKER",   { 240.0f, 228.0f, 2500.0f, 210.0f, 1.00f, 0.038f }, 0.48f, 0.76f, 1.00f, 1.75f, 0.30f },
        };
        // FAST、SLIDER、CUTTER、CURVE、T-SLIDER、SINKER の順。
        constexpr float ORIGINAL2_WEIGHTS[] = { 50.0f, 10.0f, 10.0f, 10.0f, 10.0f, 10.0f };

        constexpr PitchSetting HIKAKU_PITCHES[] = {
            { "F-FAST", { 145.0f, 131.1f, 2820.0f, 270.0f, 1.00f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.85f, 0.52f },
            { "P-FAST", { 145.0f, 132.1f, 2250.0f, 240.0f, 0.90f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.76f, 0.60f },
            { "K-FAST", { 145.0f, 133.1f, 1750.0f, 225.0f, 0.70f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.69f, 0.45f },
            { "J-FAST", { 145.0f, 132.1f, 2500.0f, 135.0f, 0.00f, 0.030f }, 0.96f, 0.95f, 0.84f, 1.69f, 0.60f },
        };
        constexpr float HIKAKU_WEIGHTS[] = { 25.0f, 25.0f, 25.0f, 25.0f };

        constexpr PitchSetting HIKAKU_SR_PITCHES[] = {
            { "YAMASLIDER",    { 140.5f, 126.8f, 2735.0f,   0.0f, 0.30f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.64f, 0.40f },
            { "SASAKISLIDER",  { 138.0f, 125.8f, 2400.0f, 330.0f, 0.45f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.82f, 0.52f },
            { "DALSLIDER",     { 134.0f, 121.0f, 2820.0f, 345.0f, 0.55f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.85f, 0.61f },
            { "SENGASLIDER",   { 138.7f, 126.6f, 2555.0f, 345.0f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.80f, 0.46f },
            { "SUGANOSLIDER",  { 135.2f, 122.8f, 2550.0f, 337.5f, 0.35f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.78f, 0.50f },
            { "TANAKASLIDER",  { 134.0f, 122.6f, 2350.0f, 315.0f, 0.35f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.64f },
            { "FUJINAMISLIDER",{ 135.2f, 122.6f, 2400.0f, 315.0f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.75f, 0.64f },
            { "MAEDASLIDER",   { 133.6f, 121.2f, 2440.0f, 337.5f, 0.40f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.72f, 0.60f },
            { "JAIROSLIDER",   { 143.7f, 131.6f, 2704.0f,  15.0f, 0.24f, 0.038f }, 1.00f, 0.72f, 0.36f, 1.72f, 0.60f },
        };
        constexpr float HIKAKU_SR_WEIGHTS[] = { 11.1f, 11.1f, 11.1f, 11.1f, 11.1f, 11.1f, 11.1f, 11.1f, 11.1f };

        template<std::size_t PitchCount, std::size_t WeightCount>
        constexpr PlayerPitchProfile MakePlayerProfile(
            const char* name,
            PitcherThrowHand throwHand,
            const PitchSetting (&pitches)[PitchCount],
            const float (&weights)[WeightCount]) noexcept
        {
            static_assert(PitchCount > 0, "A player must have at least one pitch.");
            static_assert(PitchCount == WeightCount, "Pitch and weight counts must match.");
            // 選手の代表球（先頭）の出所を全球種へ共通適用する。
            return { name, throwHand, pitches, PitchCount, weights,
                pitches[0].releaseHeightMeters, pitches[0].releaseSideOffsetMeters };
        }

        constexpr auto OHTANI_PROFILE = MakePlayerProfile("OHTANI SHOHEI", PitcherThrowHand::Right, OHTANI_PITCHES, OHTANI_WEIGHTS);
        constexpr PlayerPitchProfile PLAYER_PROFILES[] = {
            MakePlayerProfile("DARVISH YU", PitcherThrowHand::Right, DARVISH_PITCHES, DARVISH_WEIGHTS),
            OHTANI_PROFILE,
            MakePlayerProfile("YAMAMOTO YOSHINOBU", PitcherThrowHand::Right, YAMAMOTO_PITCHES, YAMAMOTO_WEIGHTS),
            MakePlayerProfile("SASAKI ROKI", PitcherThrowHand::Right, SASAKI_PITCHES, SASAKI_WEIGHTS),
            MakePlayerProfile("SENGA KODAI", PitcherThrowHand::Right, SENGA_PITCHES, SENGA_WEIGHTS),
            MakePlayerProfile("SUGANO TOMOYUKI", PitcherThrowHand::Right, SUGANO_PITCHES, SUGANO_WEIGHTS),
            MakePlayerProfile("TANAKA MASAHIRO", PitcherThrowHand::Right, TANAKA_PITCHES, TANAKA_WEIGHTS),
            MakePlayerProfile("FUJINAMI SHINTARO", PitcherThrowHand::Right, FUJINAMI_PITCHES, FUJINAMI_WEIGHTS),
            MakePlayerProfile("MAEDA KENTA", PitcherThrowHand::Right, MAEDA_PITCHES, MAEDA_WEIGHTS),
            MakePlayerProfile("FUJIKAWA KYUJI", PitcherThrowHand::Right, FUJIKAWA_PITCHES, FUJIKAWA_WEIGHTS),
            MakePlayerProfile("TAKAHASHI REI", PitcherThrowHand::Right, TAKAHASHI_PITCHES, TAKAHASHI_WEIGHTS),
            MakePlayerProfile("NOMO HIDEO", PitcherThrowHand::Right, NOMO_PITCHES, NOMO_WEIGHTS),
            MakePlayerProfile("MATUZAKA DAISUKE", PitcherThrowHand::Right, MATUZAKA_PITCHES, MATUZAKA_WEIGHTS),
            MakePlayerProfile("SASAKI KAZUHIRO", PitcherThrowHand::Right, KAZUHIRO_PITCHES, KAZUHIRO_WEIGHTS),
            MakePlayerProfile("KURODA HIROKI", PitcherThrowHand::Right, KURODA_PITCHES, KURODA_WEIGHTS),
            MakePlayerProfile("ITOU TOMOHITO", PitcherThrowHand::Right, ITOU_PITCHES, ITOU_WEIGHTS),
            MakePlayerProfile("UEHARA KOUJI", PitcherThrowHand::Right, UEHARA_PITCHES, UEHARA_WEIGHTS),
            MakePlayerProfile("SAFATE", PitcherThrowHand::Right, SAFATE_PITCHES, SAFATE_WEIGHTS),
            MakePlayerProfile("RA KNUCKLE", PitcherThrowHand::Right, RA_PITCHES, RA_WEIGHTS),
            MakePlayerProfile("FAST HIKAKU", PitcherThrowHand::Right, HIKAKU_PITCHES, HIKAKU_WEIGHTS),
            MakePlayerProfile("SR HIKAKU", PitcherThrowHand::Right, HIKAKU_SR_PITCHES, HIKAKU_SR_WEIGHTS),
            MakePlayerProfile("IMANAGA SHOTA", PitcherThrowHand::Left, IMANAGA_PITCHES, IMANAGA_WEIGHTS),
            MakePlayerProfile("KIKUCHI YUSEI", PitcherThrowHand::Left, KIKUCHI_PITCHES, KIKUCHI_WEIGHTS),
            MakePlayerProfile("YAMAMOTO MASA", PitcherThrowHand::Left, MASA_PITCHES, MASA_WEIGHTS),
            MakePlayerProfile("TYAPMAN", PitcherThrowHand::Left, TYAPMAN_PITCHES, TYAPMAN_WEIGHTS),
            MakePlayerProfile("MOINERO", PitcherThrowHand::Left, MOINERO_PITCHES, MOINERO_WEIGHTS),
            MakePlayerProfile("ORIGINAL1", PitcherThrowHand::Right, ORIGINAL1_PITCHES, ORIGINAL1_WEIGHTS),
            MakePlayerProfile("ORIGINAL2", PitcherThrowHand::Right, ORIGINAL2_PITCHES, ORIGINAL2_WEIGHTS),
        };
    }

    const PlayerPitchProfile& GetPlayerProfile(std::size_t index) noexcept
    {
        return PLAYER_PROFILES[index % std::size(PLAYER_PROFILES)];
    }

    const PlayerPitchProfile& GetOhtaniProfile() noexcept
    {
        return OHTANI_PROFILE;
    }

    std::size_t GetPlayerProfileCount() noexcept
    {
        return std::size(PLAYER_PROFILES);
    }

    std::size_t SelectWeightedPitchIndex(const PlayerPitchProfile& profile, std::mt19937& randomEngine)
    {
        if (profile.pitchCount == 0 || profile.pitches == nullptr || profile.pitchWeights == nullptr)
        {
            return 0;
        }

        float totalWeight = 0.0f;
        for (std::size_t i = 0; i < profile.pitchCount; ++i)
        {
            totalWeight += (std::max)(profile.pitchWeights[i], 0.0f);
        }

        if (totalWeight <= 0.0f)
        {
            std::uniform_int_distribution<std::size_t> distribution(0, profile.pitchCount - 1);
            return distribution(randomEngine);
        }

        std::uniform_real_distribution<float> distribution(0.0f, totalWeight);
        float selectedWeight = distribution(randomEngine);
        for (std::size_t i = 0; i < profile.pitchCount; ++i)
        {
            selectedWeight -= (std::max)(profile.pitchWeights[i], 0.0f);
            if (selectedWeight <= 0.0f)
            {
                return i;
            }
        }

        return profile.pitchCount - 1;
    }
}


