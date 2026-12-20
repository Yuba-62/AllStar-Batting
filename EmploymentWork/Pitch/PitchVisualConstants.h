#pragma once

namespace PitchScenes
{
    // 打席に入って足元を見る時間と、そこから投手へ視線を上げる時間（実秒）。
    inline constexpr float BATTER_BOX_LOOK_DOWN_SECONDS = 0.70f;
    inline constexpr float BATTER_BOX_LOOK_UP_SECONDS = 1.15f;
    inline constexpr float BATTER_BOX_PITCHER_HOLD_SECONDS = 1.0f;
    inline constexpr float BATTER_BOX_FADE_SECONDS = 0.4f;

    // ピッチャー映像の明るさ。1=元映像、1.3=30%明るくする（通常・リプレイ共通）。
    inline constexpr float PITCHER_VIDEO_BRIGHTNESS = 0.7f;
    // 投球の物理・見た目に共通する実寸値。Sceneの状態ではないため、値だけを独立させる
    inline constexpr float BASEBALL_REAL_DIAMETER_METERS = 0.073f;
    inline constexpr float BASEBALL_REAL_RADIUS_METERS = BASEBALL_REAL_DIAMETER_METERS * 0.5f;

    // ストラックアウトでは縫い目を追えるように描画上の回転をゆっくり見せる。
    inline constexpr float STRIKEOUT_VISUAL_SPIN_SCALE = 0.12f;
    // リリースからパネルまでの距離のうち、投球エフェクトが始まる位置。
    inline constexpr float STRIKEOUT_EFFECT_START_RATIO = 0.20f;

    inline constexpr float BASEBALL_MODEL_INITIAL_ROTATION_X_DEGREES = 0.0f;
    inline constexpr float BASEBALL_MODEL_INITIAL_ROTATION_Y_DEGREES = 90.0f;
    inline constexpr float BASEBALL_MODEL_INITIAL_ROTATION_Z_DEGREES = 270.0f;
    inline constexpr float BASEBALL_MODEL_REFERENCE_SPIN_AXIS_DEGREES = 270.0f;

    // フォーシーム専用の縫い目初期姿勢
    // 読み込んだモデルは無回転だと馬蹄形が縦向きなので、進行軸まわりに90度だけ回して水平へ合わせる
    inline constexpr float BASEBALL_FOUR_SEAM_INITIAL_ROTATION_X_DEGREES = 0.0f;
    inline constexpr float BASEBALL_FOUR_SEAM_INITIAL_ROTATION_Y_DEGREES = 0.0f;
    inline constexpr float BASEBALL_FOUR_SEAM_INITIAL_ROTATION_Z_DEGREES = 90.0f;
    // 総回転に対する進行軸と直交する成分の割合。投手側から見た縫い目の流れを調整する。
    inline constexpr float BASEBALL_CUTTER_MIN_VISUAL_TRANSVERSE_SPIN = 0.90f;
    inline constexpr float BASEBALL_CUTTER_MAX_VISUAL_TRANSVERSE_SPIN = 0.96f;
    inline constexpr float BASEBALL_SLIDER_SWEEPER_MAX_VISUAL_TRANSVERSE_SPIN = 0.60f;

    inline constexpr float PITCH_SLOW_MOTION_PLAYBACK_SCALE = 0.05f;
    // 変化球のエフェクトが赤くなる距離割合（0=リリース、0.5=半分、1=ゾーン到達）。
    inline constexpr float BREAKING_BALL_RED_EFFECT_DISTANCE_RATIO = 1.0f / 15.0f;
    // 自動投球のリリース観察時間（実時間）。5秒で物理時間は0.05秒だけ進む。
    // 150km/hの球でも約2mの移動に抑え、投げ始めの回転を観察できる。
    inline constexpr float RELEASE_RETURN_SECONDS = 7.2f; // 投球開始から通常速度へ戻る時間
    inline constexpr float RELEASE_CAMERA_RETURN_SECONDS = 1.0f; // 打者視点へ戻る時間（球速とは別）
    inline constexpr float RELEASE_SLOW_MOTION_SECONDS = 5.0f;
    inline constexpr float RELEASE_SLOW_MOTION_PLAYBACK_SCALE = 0.01f;
    // 9分割打撃の通常モードで、リリース直後の球を拡大して見る秒数。0で省略。
    inline constexpr float NINE_GRID_SPIN_CLOSE_UP_SECONDS = 1.5f;
    inline constexpr float NINE_GRID_SPIN_CLOSE_UP_DISTANCE_METERS = 0.42f;
    inline constexpr float NINE_GRID_SPIN_CLOSE_UP_BLEND_SECONDS = 0.30f;
    // 観察時間を延ばしても球が本塁まで進まないよう、観察中に進む物理時間を制限する。
    inline constexpr float NINE_GRID_SPIN_CLOSE_UP_MAX_FLIGHT_SECONDS = 0.04f;
    // リリース観察カメラの調整値。距離を小さく、画角を小さくすると大きく映る。
    // 距離はリリース位置から捕手側への距離、高さはリリース位置からの差。
    inline constexpr float RELEASE_CAMERA_DISTANCE_METERS = 3.0f;
    inline constexpr float RELEASE_CAMERA_HEIGHT_OFFSET_METERS = 0.25f;
    inline constexpr float RELEASE_CAMERA_FIELD_OF_VIEW_DEGREES = 32.0f;
    // カウントダウン残り1秒から、リリース後の実時間2秒までズームする。
    inline constexpr float RELEASE_CAMERA_COUNTDOWN_SECONDS = 1.0f;
    inline constexpr float RELEASE_CAMERA_AFTER_RELEASE_SECONDS = 2.0f;

    // ピッチングマシンの描画と打球当たり判定で共有する実寸値です。
    // 別々の数値を持たせず、見えている四角い本体と当たり判定の大きさを常に一致させます。
    // この値で本体・前面パネル・映像表示範囲・打球当たり判定をまとめて変更（単位m）。
    inline constexpr float PITCHING_MACHINE_SIDE_METERS = 2.50f;
    inline constexpr float PITCHING_MACHINE_FRONT_PANEL_DEPTH_METERS = 0.030f;

    inline constexpr float BASEBALL_BAT_REAL_LENGTH_METERS = 0.85f;
    inline constexpr float BASEBALL_BAT_HANDLE_HEIGHT_METERS = 1.20f;
    inline constexpr float BASEBALL_BAT_ROTATION_X_DEGREES = 250.0f;
    inline constexpr float BASEBALL_BAT_ROTATION_Y_DEGREES = 0.0f;
    inline constexpr float BASEBALL_BAT_ROTATION_Z_DEGREES = 0.0f;
    inline constexpr float BASEBALL_BAT_LOCAL_GRIP_TO_TIP_SIGN = 1.0f;

    constexpr float DegreesToRadians(float degrees)
    {
        return degrees * 3.1415926535f / 180.0f;
    }
}
