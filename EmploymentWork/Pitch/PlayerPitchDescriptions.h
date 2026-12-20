#pragma once

#include <string_view>

// 選手選択画面の紹介文を編集するファイル（UTF-8）。
// 各行の右側の文章だけを書き換え、ビルドすると画面へ反映されます。
// 左側の英語IDはPitchCatalog.cppの選手IDと一致させてください。
// 文章はゲーム内に設定した投球の紹介です。1文程度を推奨します。
namespace PlayerPitchDescriptions
{
    struct Entry
    {
        std::string_view playerId;
        const char* description;
    };

    inline constexpr Entry ENTRIES[] = {
        { "DARVISH YU", "多彩な変化球と緩急で、狙い球を絞らせない投手。" },
        { "OHTANI SHOHEI", "165km/hの速球と大きく曲がるスイーパーで打者に迫る。" },
        { "YAMAMOTO YOSHINOBU", "速球にフォークとカーブを織り交ぜ、速さと落差で勝負。" },
        { "SASAKI ROKI", "163km/hの速球と鋭く落ちるフォークを軸に攻める。" },
        { "SENGA KODAI", "力強い速球と落差のあるフォークに要注意。" },
        { "SUGANO TOMOYUKI", "速球に多彩な変化球を交ぜ、球速差でタイミングを外す。" },
        { "TANAKA MASAHIRO", "速球とスプリットを軸に、カーブやスライダーも織り交ぜる。" },
        { "FUJINAMI SHINTARO", "165km/h超の速球と高速フォークで振り遅れを誘う。" },
        { "MAEDA KENTA", "チェンジアップとスライダーで、速球との緩急をつける。" },
        { "FUJIKAWA KYUJI", "回転の強い速球を中心に、フォークとの二択で勝負。" },
        { "TAKAHASHI REI", "低いリリース位置から届く、独特の球筋を見極めよう。" },
        { "NOMO HIDEO", "高い位置から投げ込む速球と落ちるフォークで勝負。" },
        { "MATUZAKA DAISUKE", "速球を軸にスライダー・カットボール・フォークを投げ分ける。" },
        { "SASAKI KAZUHIRO", "速球と大きく減速するフォークの見極めが鍵。" },
        { "KURODA HIROKI", "シンカーやカットボールなど、動く球で芯を外す。" },
        { "ITOU TOMOHITO", "速球とスライダーの二種類で打者に挑む。" },
        { "UEHARA KOUJI", "速球と、落ち方の異なる三種類のフォークで芯を外す。" },
        { "SAFATE", "高いリリース位置からの156km/hの速球とフォークで勝負。" },
        { "RA KNUCKLE", "速さの異なるナックルが、予測しにくい軌道で揺れる。" },
        { "FAST HIKAKU", "速球の違いを見比べながら、打つタイミングをつかもう。" },
        { "SR HIKAKU", "回転による球筋の違いを見極めて打ち返そう。" },
        { "IMANAGA SHOTA", "左腕の速球を中心に、フォークやスイーパーを織り交ぜる。" },
        { "KIKUCHI YUSEI", "156.5km/hの速球と高速スライダーを軸に攻める左腕。" },
        { "YAMAMOTO MASA", "回転の強い速球とシンカー、遅いカーブで緩急をつける。" },
        { "TYAPMAN", "170km/h超の速球にフォークとスライダーを交ぜる左腕。" },
        { "MOINERO", "左腕の速球とチェンジアップの球速差でタイミングを外す。" },
        { "ORIGINAL1", "球の回転がとんでもない投手。" },
        { "ORIGINAL2", "全球種球速が高速な投手。" },
    };

    inline const char* Get(std::string_view playerId)
    {
        for (const auto& entry : ENTRIES)
        {
            if (entry.playerId == playerId) return entry.description;
        }
        return "球筋を見極めて、一打席勝負に挑もう。";
    }
}
