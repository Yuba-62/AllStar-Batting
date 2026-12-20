#include "Pitch/SelectionUi.h"
#include "Pitch/PitchWheel.h"
#include "Pitch/PitchDebugScene.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Core/Input.h"
#include "Pitch/PitchAssetCache.h"
#include "Pitch/PitchModeStrategy.h"
#include "Pitch/PitchScenes.h"
#include "Pitch/PitchTargeting.h"
#include "Pitch/PitchVisualConstants.h"
#include "Pitch/PlayAudio.h"
#include "Pitch/StrikeoutAudio.h"
#include "Pitch/StrikeoutBoard.h"

namespace PitchScenes
{

PitchDebugScene::PitchDebugScene(
    PitchAssetCache& assets,
    std::unique_ptr<IPitchModeStrategy> pitchMode,
    BattingControlMode battingControlMode,
    bool realSpeed, bool strikeout, bool practice, QuizMode quiz, bool ladder)
    : m_assets(assets)
    , m_pitchMode(std::move(pitchMode))
    , m_battingControlMode(battingControlMode)
    , m_isBeginnerMode(quiz == QuizMode::None && realSpeed && battingControlMode == BattingControlMode::NineGrid)
    , m_isRealSpeedMode(realSpeed && battingControlMode == BattingControlMode::NineGrid)
    , m_isStrikeout(strikeout)
    , m_isLadder(ladder)
    , m_isPractice(practice)
    , m_quizMode(quiz)
{
    if (!m_pitchMode)
    {
        m_pitchMode = CreateManualPitchModeStrategy();
    }
}

PitchDebugScene::~PitchDebugScene()
{
    if (m_isStrikeout) StrikeoutAudio::Stop();
    else if (!m_isPredictionOnly) PlayAudio::Stop();
}

void PitchDebugScene::Init()
{
    m_assets.LoadGameplayAssets();
    if (m_isLadder) BuildLadder();
    PlayAudio::WarmUp();
    if (m_isStrikeout)
    {
        StrikeoutAudio::Prepare();
        CenterStrikeoutAim();
    }
    // 晴れた昼の空に近い背景色。球モデルの輪郭とテクスチャが暗い背景に沈まないようにする
    SetClearColor(0.58f, 0.78f, 0.92f, 1.0f);
    ApplyDebugCamera();
    GetCamera().SetFieldOfView(42.0f);

    // 打撃側へ、投球Sceneと同じ実寸ストライクゾーンとホーム手前のミート位置を渡す
    m_battingSystem.Configure(
        STRIKE_ZONE_WIDTH_METERS * 0.5f,
        STRIKE_ZONE_BOTTOM_HEIGHT_METERS,
        STRIKE_ZONE_TOP_HEIGHT_METERS,
        m_battingControlMode == BattingControlMode::NineGrid ? STRIKE_ZONE_Z_METERS : BATTING_CONTACT_PLANE_Z_METERS,
        m_battingControlMode);
    ResetPitch();
}

void PitchDebugScene::Update(float deltaTime)
{
    m_pitchRenderStep = 0.f;
    if (!m_isStrikeout && !m_pitchMode->UsesRandomPitchSelection() && Input::IsKeyPressed(VK_F4))
        m_pitchingMachineVisible = !m_pitchingMachineVisible;
    m_interpolateZoomCamera = false;
    if (Input::IsKeyPressed(VK_F3))
    {
        m_soundEnabled = !m_soundEnabled;
        if (!m_soundEnabled)
        {
            StrikeoutAudio::Stop();
            if (!m_isStrikeout) PlayAudio::Stop();
        }
        else if (m_isStrikeout)
        {
            StrikeoutAudio::Prepare();
        }
    }
    BaseballFieldRenderer::UpdateNeighborBays(m_centerActivity, deltaTime, m_soundEnabled && !m_isPredictionOnly);
    if (m_isStrikeout)
    {
        UpdateStrikeout(deltaTime);
        return;
    }
    m_contactFeedbackAge += (std::max)(deltaTime, 0.0f);
    m_homeRunCelebrationAge += (std::max)(deltaTime, 0.0f);
    if (Input::IsKeyPressed(VK_F1)) m_showAnalysis = !m_showAnalysis;
    if (Input::IsKeyPressed(VK_F2)) m_feedbackEnabled = !m_feedbackEnabled;
    // 将来GameObjectを追加しても動くよう、基底Sceneの更新を残す
    Scene::Update(deltaTime);

    if (m_ladderPitcherIntroRemaining > 0.f)
    {
        m_ladderPitcherIntroRemaining = (std::max)(0.f, m_ladderPitcherIntroRemaining - deltaTime);
        return;
    }

    if (m_showMatchResults)
    {
        UpdateMatchResults();
        return;
    }

    if (m_isAtBatEndActive)
    {
        m_atBatEndTimer += (std::max)(deltaTime, 0.0f);
        if (m_atBatEndTimer >= AT_BAT_END_GROW_SECONDS + AT_BAT_END_HOLD_SECONDS)
        {
            m_isAtBatEndActive = false;
            if (m_pitchMode->UsesRandomPitchSelection() && m_matchPitchNumber >= MATCH_PITCH_LIMIT)
            {
                m_showMatchResults = true;
                return;
            }
            // 最後の投球記録を残したまま、終了演出からリプレイへ進む。
            if (!m_skipFinalReplay && m_replaySamples.size() >= 2)
            {
                BeginReplay();
            }
            else
            {
                // 記録が不足している場合のみ、再生を省略して選手選択へ戻す。
                m_isSlowMotionEnabled = false;
                ResetPitch();
                ApplyDebugCamera(0.0f);
            }
        }
        return;
    }

    // リプレイ中は通常の投球・打撃入力と物理更新を止め、記録済みデータだけを再生する
    // これにより矢印キーやSpaceがリプレイ中のボール状態を書き換えることもない
    if (m_isReplayActive)
    {
        UpdateReplay(deltaTime);
        return;
    }

    if (m_canSkipAfterFarWall && (Input::IsKeyPressed(VK_RETURN) || Input::IsKeyPressed(VK_LBUTTON)))
    {
        m_canSkipAfterFarWall = false;
        BeginPitchArrivalWait();
        m_isSlowMotionEnabled = false;
        if (m_isLadder) ContinueLadder();
        else if (!m_isPractice && m_pitchMode->UsesRandomPitchSelection() && m_matchPitchNumber >= MATCH_PITCH_LIMIT)
        {
            m_skipFinalReplay = true;
            m_isAtBatEndActive = true;
            m_atBatEndTimer = 0.0f;
        }
        else
        {
            ResetPitch();
            ApplyDebugCamera(0.0f);
        }
        return;
    }

    // 選択中は球場のカメラと投球タイマーを止め、選択入力だけを処理する。
    if (CanChangeSelectedPlayer() || m_isBatterSelectionActive)
    {
        UpdateInput(deltaTime);
        return;
    }

    if (IsBatterBoxIntroActive())
    {
        m_batterBoxIntroRemainingSeconds = (std::max)(0.0f,
            m_batterBoxIntroRemainingSeconds - (std::max)(deltaTime, 0.0f));
        ApplyBatterBoxIntroCamera();
        return;
    }

    // 投球入力を処理する前に待機状態を保存し、Spaceや自動投球開始の直前2秒をリプレイへ残す
    if (m_quizFeedbackSeconds > 0.0f)
    {
        m_quizFeedbackSeconds = (std::max)(0.f, m_quizFeedbackSeconds - deltaTime);
        if (m_quizFeedbackSeconds == 0.f)
        {
            m_quizPitchShown = false;
            if (m_matchPitchNumber == QuizLength()) m_showMatchResults = true;
            else ResetPitch();
        }
        return;
    }
    if (!IsQuiz()) UpdateReplayPreRoll(deltaTime);

    UpdateInput(deltaTime);
    if (m_quizFeedbackSeconds > 0.f) return;

    // 投球速度やEnterによるスロー解除に依存しない、カメラ専用の実時間。
    m_releaseCameraRemainingSeconds = (std::max)(
        0.0f, m_releaseCameraRemainingSeconds - (std::max)(deltaTime, 0.0f));

    // 自動リリースを先に確定し、投げ始めのフレームから打撃と投球の時間を揃える。
    if (!m_battingSystem.IsHitStopActive())
    {
        const bool wasPitching = m_isPitching;
        UpdateAutoPitch(deltaTime);
        // リリースが確定したフレームのクリックも、物理更新前に受け付ける。
        if (m_isRealSpeedMode && !wasPitching && m_isPitching) UpdateNineGridInput(deltaTime);
    }
    const float realDeltaTime = (std::max)(deltaTime, 0.0f);
    const float closeUpStep = IsPitchSpinCloseUpActive()
        ? (std::min)(realDeltaTime, m_pitchSpinCloseUpRemainingSeconds) : 0.0f;
    m_releaseSlowMotionFrameScale = 1.0f;
    if (m_isPitching && m_battingControlMode != BattingControlMode::NineGrid && m_releaseSlowMotionRemainingSeconds > 0.0f)
    {
        const float slowSeconds = (std::min)(realDeltaTime, m_releaseSlowMotionRemainingSeconds);
        // 5秒をまたいだ残り時間は通常速度。FPSによって観察時間が変わるのを防ぐ。
        m_releaseSlowMotionFrameScale = realDeltaTime > 0.0f
            ? (slowSeconds * RELEASE_SLOW_MOTION_PLAYBACK_SCALE + realDeltaTime - slowSeconds) / realDeltaTime
            : RELEASE_SLOW_MOTION_PLAYBACK_SCALE;
        m_releaseSlowMotionRemainingSeconds -= slowSeconds;
    }

    if (m_releaseReturnRemaining > 0.0f && m_isPitching)
    {
        const float step = realDeltaTime - closeUpStep;
        const float t = std::clamp(1.0f - (m_releaseReturnRemaining-step*.5f)/RELEASE_RETURN_SECONDS, 0.0f, 1.0f);
        const float ease = t*t*(3.0f-2.0f*t);
        m_releaseSlowMotionFrameScale = RELEASE_SLOW_MOTION_PLAYBACK_SCALE +
            (1.0f-RELEASE_SLOW_MOTION_PLAYBACK_SCALE)*ease;
        if (closeUpStep > 0.0f)
        {
            const float closeUpScale = (std::min)(RELEASE_SLOW_MOTION_PLAYBACK_SCALE,
                NINE_GRID_SPIN_CLOSE_UP_MAX_FLIGHT_SECONDS /
                    (std::max)(NINE_GRID_SPIN_CLOSE_UP_SECONDS, closeUpStep));
            // 拡大終了をまたぐフレームでは、それぞれの区間の倍率で進める。
            m_releaseSlowMotionFrameScale =
                (closeUpStep * closeUpScale + step * m_releaseSlowMotionFrameScale) / realDeltaTime;
        }
        m_releaseReturnRemaining = (std::max)(0.0f, m_releaseReturnRemaining-step);
    }

    // スイングは投球と同じスローモーション倍率で進める
    // ヒットストップの解除時間だけはBattingSystem内で実時間を使う
    const float simulationDeltaTime =
        realDeltaTime * GetPitchPlaybackScale();
    m_battingSystem.Update(simulationDeltaTime, deltaTime);

    if (!m_battingSystem.IsHitStopActive())
    {
        UpdateRockPhysics(deltaTime);
        UpdateBattedBall(deltaTime);
        UpdatePitchAfterArrival(deltaTime);
    }
    m_pitchSpinCloseUpRemainingSeconds = (std::max)(0.0f, m_pitchSpinCloseUpRemainingSeconds - closeUpStep);

    // リプレイ・終了表示へ移ったフレームはカメラをそのまま描画へ渡す。
    if (m_isReplayActive || m_isAtBatEndActive)
    {
        return;
    }
    UpdateBall(deltaTime);
    if (m_isPitching && m_battingControlMode == BattingControlMode::NineGrid && !m_isRealSpeedMode &&
        (m_releaseReturnRemaining > 0.f || m_isReleaseCameraActive))
    {
        m_previousZoomCamera = GetCamera();
        m_interpolateZoomCamera = true;
    }
    UpdateCameraInput(deltaTime);
}

void PitchDebugScene::Draw()
{
    if (m_isStrikeout)
    {
        DrawStrikeout();
        return;
    }
    // GameObjectを追加した場合に先に描画し、その上へデバッグ表示を重ね
    Scene::Draw();
    if (m_interpolateZoomCamera)
    {
        // 球の描画位置と同じ物理フレーム間を補間し、回転観察中の中心を固定する。
        const float t = PitchRenderFraction();
        Camera camera = GetCamera();
        camera.SetPosition(LerpVector3(m_previousZoomCamera.GetPosition(), GetCamera().GetPosition(), t));
        camera.SetTarget(LerpVector3(m_previousZoomCamera.GetTarget(), GetCamera().GetTarget(), t));
        camera.SetFieldOfView(m_previousZoomCamera.GetFieldOfView() +
            (GetCamera().GetFieldOfView() - m_previousZoomCamera.GetFieldOfView()) * t);
        Renderer::SetCamera(camera);
    }
    if (ShowingZoneReplay())
    {
        Camera replay = GetCamera();
        const Vector3 zone{0, STRIKE_ZONE_CENTER_HEIGHT_METERS, STRIKE_ZONE_Z_METERS};
        replay.SetPosition(zone + Vector3{0,0,2.f});
        replay.SetTarget(zone);
        replay.SetFieldOfView(34.f);
        Renderer::SetCamera(replay);
    }
    DrawDebugView();
    if (m_ladderPitcherIntroRemaining > 0.f)
    {
        DrawLadderPitcherIntro();
        return;
    }
    if (m_batterBoxIntroRemainingSeconds > BATTER_BOX_FADE_SECONDS) return;
    if (m_showMatchResults)
    {
        DrawMatchResults();
        return;
    }
    DrawNineGridHud(static_cast<float>(Renderer::GetScreenWidth()),
        static_cast<float>(Renderer::GetScreenHeight()));
    if (m_isAtBatEndActive)
    {
        DrawAtBatEndLabel(static_cast<float>(Renderer::GetScreenWidth()),
            static_cast<float>(Renderer::GetScreenHeight()));
    }
    else if (!IsQuiz())
    {
        DrawPitchCallLabel(static_cast<float>(Renderer::GetScreenWidth()),
            static_cast<float>(Renderer::GetScreenHeight()));
    }
    if (IsBatterBoxIntroActive())
        Renderer::DrawFilledRect(0,0,static_cast<float>(Renderer::GetScreenWidth()),static_cast<float>(Renderer::GetScreenHeight()),
            0,0,0,SmoothStep01(m_batterBoxIntroRemainingSeconds/BATTER_BOX_FADE_SECONDS));
}

const PlayerPitchProfile& PitchDebugScene::GetCurrentPlayerProfile() const
{
    return PitchCatalog::GetPlayerProfile(static_cast<size_t>(m_playerIndex));
}

const PitchSetting* PitchDebugScene::GetCurrentPitchSettings() const
{
    return GetCurrentPlayerProfile().pitches;
}

size_t PitchDebugScene::GetPitchSettingCount() const
{
    return GetCurrentPlayerProfile().pitchCount;
}

const PitchSetting& PitchDebugScene::GetCurrentPitchSetting() const
{
    return GetCurrentPitchSettings()[static_cast<size_t>(m_pitchType)];
}

void PitchDebugScene::ApplyCurrentPlayerThrowHand()
{
    m_pitcherThrowHand = GetCurrentPlayerProfile().throwHand;
}

void PitchDebugScene::BuildLadder()
{
    std::vector<int> candidates;
    int finalPitcher = -1;
    for (int i = 0; i < static_cast<int>(PitchCatalog::GetPlayerProfileCount()); ++i)
    {
        const std::string_view name = PitchCatalog::GetPlayerProfile(i).name;
        if (name == "DARVISH YU") finalPitcher = i;
        else if (name != "FAST HIKAKU" && name != "SR HIKAKU") candidates.push_back(i);
    }
    std::shuffle(candidates.begin(), candidates.end(), m_randomEngine);
    const auto count = [](int i) { return PitchCatalog::GetPlayerProfile(i).pitchCount; };
    std::stable_sort(candidates.begin(), candidates.end(), [&](int a, int b) { return count(a) < count(b); });
    m_ladderPitchers.clear();
    for (int player : candidates)
        if (m_ladderPitchers.empty() || count(m_ladderPitchers.back()) != count(player))
            m_ladderPitchers.push_back(player);
    if (finalPitcher >= 0) m_ladderPitchers.push_back(finalPitcher);
    m_ladderStage = 0;
    SetLadderPitcher();
}

void PitchDebugScene::SetLadderPitcher()
{
    m_playerIndex = m_ladderPitchers[m_ladderStage];
    m_pitchType = 0;
    ApplyCurrentPlayerThrowHand();
    m_assets.PreloadPitchVideo(UsesUnderhandPitchVideo());
}

void PitchDebugScene::ContinueLadder()
{
    if (m_score >= LADDER_POINTS_PER_PITCHER)
    {
        if (m_ladderStage + 1 == m_ladderPitchers.size())
        {
            m_showMatchResults = true;
            return;
        }
        ++m_ladderStage;
        ClearMatchResults();
        SetLadderPitcher();
        m_ladderPitcherIntroRemaining = LADDER_PITCHER_INTRO_SECONDS;
    }
    else if (m_matchPitchNumber >= MATCH_PITCH_LIMIT)
    {
        m_showMatchResults = true;
        return;
    }
    m_isPlayerSelectionLocked = true;
    ResetPitch();
}

void PitchDebugScene::CyclePlayer(int direction)
{
    if (m_isLadder) return;
    const int playerCount = static_cast<int>(PitchCatalog::GetPlayerProfileCount());
    m_playerIndex = (m_playerIndex + direction + playerCount) % playerCount;
    m_pitchType = 0;
    ApplyCurrentPlayerThrowHand();
    ResetPitch();
}

bool PitchDebugScene::CanChangeSelectedPlayer() const
{
    // 手動投球では矢印キーを照準移動に使う。
    return (m_isStrikeout || m_pitchMode->UsesRandomPitchSelection()) &&
        !m_isPlayerSelectionLocked &&
        !m_isBatterSelectionActive &&
        !m_isAtBatEndActive &&
        !m_isAutoPitchSequenceActive &&
        !m_isPitching &&
        !m_isBattedBallFlying &&
        !m_isWaitingAfterPitch &&
        !m_isReplayActive &&
        !m_battingSystem.IsHitStopActive();
}

int PitchDebugScene::SelectWeightedPitchIndex()
{
    return static_cast<int>(PitchCatalog::SelectWeightedPitchIndex(GetCurrentPlayerProfile(), m_randomEngine));
}

void PitchDebugScene::SetZoneQuizTarget()
{
    // 0～8 はゾーン内の9区画、9～12 は外側の上下左右。
    const bool strike = std::bernoulli_distribution(0.5)(m_randomEngine);
    const int course = strike ? std::uniform_int_distribution<int>(0,8)(m_randomEngine)
                              : std::uniform_int_distribution<int>(9,12)(m_randomEngine);
    const auto unit = [&] { return std::uniform_real_distribution<float>(.12f,.88f)(m_randomEngine); };
    const float w = STRIKE_ZONE_WIDTH_METERS, h = STRIKE_ZONE_HEIGHT_METERS;
    float x = (unit() - .5f)*w;
    float y = STRIKE_ZONE_BOTTOM_HEIGHT_METERS + unit()*h;
    if (course < 9)
    {
        x = ((course%3 + unit())/3.f - .5f)*w;
        y = STRIKE_ZONE_BOTTOM_HEIGHT_METERS + (course/3 + unit())*h/3.f;
    }
    else
    {
        const float gap = BASEBALL_REAL_RADIUS_METERS + .025f + .15f*unit();
        if (course == 9) y = STRIKE_ZONE_TOP_HEIGHT_METERS + gap;
        if (course == 10) y = STRIKE_ZONE_BOTTOM_HEIGHT_METERS - gap;
        if (course == 11) x = -w*.5f-gap;
        if (course == 12) x = w*.5f+gap;
    }
    m_targetOffsetX = x*TARGET_OFFSET_PIXELS_PER_METER;
    m_targetOffsetY = (STRIKE_ZONE_CENTER_HEIGHT_METERS-y)*TARGET_OFFSET_PIXELS_PER_METER;
}

void PitchDebugScene::SetRandomAutoPitchTarget()
{
    if (IsZoneQuiz()) { SetZoneQuizTarget(); return; }
    // Aキー・Sキーのどちらも、ボール球50%・ストライク球50%の同率で選ぶ
    // 2つの自動打撃モードはこの共通抽選を使うため、片方だけ割合がずれないようにします。
    constexpr float STRIKE_ZONE_TARGET_RATE = 1.0f;
    constexpr float OUTSIDE_MARGIN_METERS = 0.10f;

    // ボール中心がゾーン外でも球の外周が線へ触れればストライクなので、半径+5mmぶん境界から離する
    constexpr float BALL_ZONE_CLEARANCE_METERS = BASEBALL_REAL_RADIUS_METERS + 0.005f;

    const PitchTargeting::StrikeZone strikeZone{
        STRIKE_ZONE_WIDTH_METERS * 0.5f,
        STRIKE_ZONE_BOTTOM_HEIGHT_METERS,
        STRIKE_ZONE_TOP_HEIGHT_METERS,
    };
    const PitchTargeting::TargetPoint target = PitchTargeting::SelectAutoPitchTarget(
        m_randomEngine,
        strikeZone,
        STRIKE_ZONE_TARGET_RATE,
        OUTSIDE_MARGIN_METERS,
        BALL_ZONE_CLEARANCE_METERS);

    m_targetOffsetX = target.xMeters * TARGET_OFFSET_PIXELS_PER_METER;
    m_targetOffsetY = (STRIKE_ZONE_CENTER_HEIGHT_METERS - target.yMeters) * TARGET_OFFSET_PIXELS_PER_METER;
}

void PitchDebugScene::RandomizeTimingBattingAimForNextAtBat()
{
    if (m_battingControlMode == BattingControlMode::NineGrid) return;
    // IJKLで操作するミートカーソル版は従来の位置を維持し、Xキーだけのタイミング打撃にだけ適用する。
    if (m_battingSystem.UsesMeetCursor())
    {
        return;
    }

    // 元サイズへ戻したカーソル全体がゾーン内へ収まるよう、半幅・半高さぶん内側から中心を抽選する。
    // この関数は打席終了後だけ呼ぶため、ボール・ストライク・ファウルで同じ打席が続く間は位置が変わらない。
    const Vector3 cursorHalfExtents = m_battingSystem.GetAimHalfExtents();
    std::uniform_real_distribution<float> aimXDistribution(
        -STRIKE_ZONE_WIDTH_METERS * 0.5f + cursorHalfExtents.x,
        STRIKE_ZONE_WIDTH_METERS * 0.5f - cursorHalfExtents.x);
    std::uniform_real_distribution<float> aimYDistribution(
        STRIKE_ZONE_BOTTOM_HEIGHT_METERS + cursorHalfExtents.y,
        STRIKE_ZONE_TOP_HEIGHT_METERS - cursorHalfExtents.y);

    m_battingSystem.SetAimPosition(
        aimXDistribution(m_randomEngine),
        aimYDistribution(m_randomEngine));
}

void PitchDebugScene::PrepareRandomPitch()
{
    if (!IsNineGridPractice() && !m_quizPitchShown) m_pitchType = SelectWeightedPitchIndex();
    if (!IsZoneQuiz() || !m_quizPitchShown) SetRandomAutoPitchTarget();

    // ナックルを含め、今回の1球で使うランダム成分と物理軌道もここで確定する
    // 待機後はこの状態をそのまま使うので、構えている位置と実際の投球開始位置が一致する
    if (!IsZoneQuiz() || !m_quizPitchShown) RefreshKnucklePitchRandomness(GetCurrentPitchSetting());
    ResetRockPhysics();
    ResetBatterEyeLookTarget();
}

void PitchDebugScene::BeginAutoPitchSequence()
{
    if (m_isSideChangePending)
    {
        m_outCount = 0;
        m_occupiedBases = { false, false, false };
        m_isSideChangePending = false;
    }

    // 初球もリプレイ後の次球も、3カウントを最初から開始する。
    m_autoPitchWaitTimer = 0.0f;
    m_isAutoPitchSequenceActive = !IsNineGridPractice();

    // 今回の球種と狙い位置を打者から隠す。
    m_isAutoPitchResultRevealed = false;

    PrepareRandomPitch();
    if (m_battingControlMode == BattingControlMode::NineGrid && !m_isRealSpeedMode && !m_quizPitchShown)
        PreparePitchWheelAngles();
    if (m_battingControlMode == BattingControlMode::NineGrid)
        PrepareNineGridMarker();
    if (m_isRealSpeedMode)
    {
        m_hasRealSpeedAim = false;
        m_nineGridChoice = NineGridChoice::Undecided;
    }
    if (m_matchPitchNumber == 0 && !m_quizPitchShown)
    {
        m_cameraController.SetBatterView(m_isSelectedBatterRightHanded, GetReleasePoint3D());
        ApplyDebugCamera(0.0f);
        m_batterBoxIntroRemainingSeconds = BATTER_BOX_LOOK_DOWN_SECONDS + BATTER_BOX_LOOK_UP_SECONDS +
            BATTER_BOX_PITCHER_HOLD_SECONDS + 2.f * BATTER_BOX_FADE_SECONDS;
        ApplyBatterBoxIntroCamera();
    }
}

void PitchDebugScene::StartSelectedPitch()
{
    m_pitchHistoryRecorded = false;
    if (!IsQuiz() && (m_pitchMode->UsesRandomPitchSelection() || m_isStrikeout)) ++m_matchPitchNumber;
    m_pitchEffectTrail.clear();
    // 自動投球ではカウント開始時に物理状態まで準備済み
    const bool usePreparedAutoPitchState =
        (m_pitchMode->UsesRandomPitchSelection() || (m_isPractice && m_isStrikeout)) && m_isAutoPitchSequenceActive;

    // 3アウト直後は結果／リプレイ中だけO=3を残し、次の投球を始めるここで新しい攻撃へ切り替える
    // 得点は試合中ずっと保持し、アウト数と走者だけを初期状態へ戻す
    if (m_isSideChangePending)
    {
        m_outCount = 0;
        m_occupiedBases = { false, false, false };
        m_isSideChangePending = false;
    }

    // この1球の見逃し・打撃結果を、B/S/Oや走者へちょうど1回だけ反映できる状態にする
    m_hasProcessedCurrentPitchForGameState = false;

    ClearBattedBallOutcome();

    // 待機中に保存した直近2秒は消さず、その末尾から投球・打球の記録を続ける
    // 再生用の一時状態だけを戻し、リリース前映像と本投球を1本のリプレイへつなぐ
    m_replayPlaybackTimeSeconds = 0.0f;
    m_replayBatSwingProgress = 0.0f;
    m_replayBattedBallTrailPointCount = 0;
    m_replayIsRightHandedBatter = IsRightHandedBatter();
    m_replayIsRightHandedPitcher =
        m_pitcherThrowHand == PitcherThrowHand::Right;
    m_replayOutcomeTimeSeconds = -1.0f;
    m_isReplayActive = false;
    m_replayCameraMode = ReplayCameraMode::Catcher;
    m_isReplayBroadcastFollowingBall = false;
    m_isReplayHomeRunCameraFrozen = false;
    m_replayHomeRunCameraFreezeTimerSeconds = 0.0f;
    m_pitchTimer = 0.0f;
    m_isPitching = true;
    m_releaseCameraRemainingSeconds = m_pitchMode->UsesRandomPitchSelection()
        ? RELEASE_CAMERA_AFTER_RELEASE_SECONDS : 0.0f;
    // A/S両方の自動投球で、リリース直後だけ観察用スローを開始する。
    m_releaseSlowMotionRemainingSeconds = m_pitchMode->UsesRandomPitchSelection()
        ? RELEASE_SLOW_MOTION_SECONDS : 0.0f;
    m_releaseSlowMotionFrameScale = m_pitchMode->UsesRandomPitchSelection()
        ? RELEASE_SLOW_MOTION_PLAYBACK_SCALE : 1.0f;
    m_autoPitchWaitTimer = 0.0f;
    m_isAutoPitchSequenceActive = false;

    // 自動投球はリリース後も球種と赤十字を隠し、捕手到達またはバット接触後に初めて公開する
    if (m_pitchMode->UsesRandomPitchSelection())
    {
        m_isAutoPitchResultRevealed = false;
    }
    m_pitchArrivedTimer = 0.0f;
    m_isWaitingAfterPitch = false;
    m_isBattedBallFlying = false;
    m_battedBallFlightTimer = 0.0f;
    m_battedBallTrail.clear();
    m_battingSystem.BeginPitch();
    if (!usePreparedAutoPitchState)
    {
        // 手動投球では投球開始時に、選択中の球種設定からリリース位置と物理状態を作る
        // 矢印キーで狙いを動かすたびにナックル乱数を再抽選せず、1球の中では同じズレを使う
        RefreshKnucklePitchRandomness(GetCurrentPitchSetting());
        ResetRockPhysics();
    }
    else
    {
        // 自動投球は準備時に計算した速度・回転・変化を保ち、位置だけ設定値へ明示的に固定する
        m_rockState.position = GetReleasePoint3D(GetCurrentPitchSetting());
    }
    ResetBatterEyeLookTarget();

    // 直前2秒の末尾と同じ時刻へリリース状態を上書きし、次フレームから投球時間を連続加算する
    if (m_battingControlMode == BattingControlMode::NineGrid)
    {
        m_releaseReturnRemaining = m_isRealSpeedMode ? 0.0f : RELEASE_RETURN_SECONDS;
        m_pitchSpinCloseUpRemainingSeconds = UsesAutomaticBattingSelection() && !IsNineGridPractice() ? 0.0f :
            (std::max)(0.0f, NINE_GRID_SPIN_CLOSE_UP_SECONDS);
        m_releaseSlowMotionRemainingSeconds = 0.0f;
        if (!m_isRealSpeedMode && !usePreparedAutoPitchState) PreparePitchWheelAngles();
        if (IsQuiz()) m_quizPitchShown = true;
        m_selectedBattingPitch = UsesAutomaticBattingSelection() ? m_pitchType : 0;

        m_wheelElapsed = 0.0f;
        m_wheelClickTime = 0.0f;
        m_nineGridChoice = UsesAutomaticBattingSelection() ? NineGridChoice::Swing : NineGridChoice::Undecided;
        if (m_isRealSpeedMode && !m_hasRealSpeedAim) m_nineGridChoice = NineGridChoice::Undecided;
        m_nineGridColumn = 1;
        m_nineGridRow = 1;
        m_isSlowMotionEnabled = false;
        if (!m_isRealSpeedMode) ApplyNineGridAim();
        // 球種・乱数・左右投手を含む今回の物理状態から打撃面までの時間を求める。
        if (!usePreparedAutoPitchState) PrepareNineGridMarker();
        PhysicsState predicted = m_rockState;
        float elapsed = 0.0f;
        m_autoSwingContactTimeSeconds = m_pitchDurationSeconds;
        constexpr float step = 0.001f;
        while (elapsed < m_pitchDurationSeconds)
        {
            const PhysicsState previous = predicted;
            predicted = BallPhysics::IntegrateRK4(predicted, m_rockParameters, step);
            if (previous.position.z <= STRIKE_ZONE_Z_METERS &&
                predicted.position.z >= STRIKE_ZONE_Z_METERS)
            {
                const float ratio = (STRIKE_ZONE_Z_METERS - previous.position.z) /
                    (predicted.position.z - previous.position.z);
                m_autoSwingContactTimeSeconds = elapsed + step * ratio;
                break;
            }
            elapsed += step;
        }
    }
    RecordReplaySample(0.0f, false);
}

void PitchDebugScene::ApplyNineGridAim()
{
    // 捕手視点の画面右はワールド-X。UIの上段は高めに対応する。
    m_battingSystem.SetAimPosition(
        (1 - m_nineGridColumn) * STRIKE_ZONE_WIDTH_METERS / 3.0f,
        STRIKE_ZONE_TOP_HEIGHT_METERS - (m_nineGridRow + 0.5f) * STRIKE_ZONE_HEIGHT_METERS / 3.0f);
}

bool PitchDebugScene::CanAnswerPitchQuiz() const
{
    return IsQuiz() && m_quizPitchShown && m_quizFeedbackSeconds == 0.f && !IsPitchSpinCloseUpActive();
}

void PitchDebugScene::RecordQuizAnswer(bool correct)
{
    ++m_matchPitchNumber;
    if (correct) ++m_quizCorrectCount;
    m_quizFeedbackSeconds = IsZoneQuiz() ? 1.0f + ZONE_REPLAY_SECONDS : 1.6f;
}

void PitchDebugScene::UpdateNineGridInput(float deltaTime)
{
    if (IsPitchSpinCloseUpActive()) return;
    if (IsZoneQuiz())
    {
        if (!CanAnswerPitchQuiz()) return;
        const bool strike = SelectionUi::Click(SelectionUi::ZoneAnswer(true));
        if (strike || SelectionUi::Click(SelectionUi::ZoneAnswer(false)))
        {
            m_quizPickedStrike = strike;
            RecordQuizAnswer(strike == m_battingSystem.IsBallInsideStrikeZone(
                m_nineGridActualArrival, BASEBALL_REAL_RADIUS_METERS));
        }
        return;
    }
    if (m_isRealSpeedMode)
    {
        if (CanChangeSelectedPlayer() || m_isBatterSelectionActive || m_isReplayActive ||
            m_isBattedBallFlying || m_isAtBatEndActive ||
            !m_isPitching || m_rockState.position.z >= STRIKE_ZONE_Z_METERS) return;
        const auto l = PitchWheel::Get(static_cast<float>(Renderer::GetScreenWidth()),static_cast<float>(Renderer::GetScreenHeight()));
        const auto mouse = Input::GetMousePosition();
        const float dx = mouse.x - l.x, dy = mouse.y - l.y;
        if (!Input::IsKeyPressed(VK_LBUTTON) || std::fabs(dx) > l.halfW() || std::fabs(dy) > l.halfH()) return;
        m_battingSystem.SetAimPosition(-dx / l.halfW() * STRIKE_ZONE_WIDTH_METERS * .5f,
            STRIKE_ZONE_CENTER_HEIGHT_METERS - dy / l.halfH() * STRIKE_ZONE_HEIGHT_METERS * .5f);
        m_hasRealSpeedAim = true;
        m_wheelClickTime = m_wheelElapsed; // 照準と打ち分けは最後の有効クリックで確定する。
        m_nineGridChoice = NineGridChoice::Swing;
        return;
    }
    if (IsQuiz())
    {
        if (!CanAnswerPitchQuiz()) return;
    }
    else if (m_battingControlMode != BattingControlMode::NineGrid || !m_isPitching ||
        m_rockState.position.z >= STRIKE_ZONE_Z_METERS) return;
    const auto l=PitchWheel::Get(static_cast<float>(Renderer::GetScreenWidth()),static_cast<float>(Renderer::GetScreenHeight()));
    const POINT mouse=Input::GetMousePosition();
    const float dx=mouse.x-l.x,dy=mouse.y-l.y,r=std::sqrt(dx*dx+dy*dy);
    const int sector=PitchWheel::SectorAt(std::atan2(dy,dx),m_pitchWheelAngles);
    m_pitchWheelHovered=sector>=0 && r>=140*l.s &&
        r<=PitchWheel::OuterRadius(m_pitchWheelHoverAmounts[sector])*l.s ? sector : -1;
    const float blend=1.0f-std::exp(-PitchWheel::HOVER_RESPONSE*(std::max)(deltaTime,0.0f));
    for(int i=0;i<static_cast<int>(m_pitchWheelHoverAmounts.size());++i)
        m_pitchWheelHoverAmounts[i]+=((i==m_pitchWheelHovered?1.0f:0.0f)-m_pitchWheelHoverAmounts[i])*blend;
    if (IsQuiz())
    {
        if (m_pitchWheelHovered >= 0 && Input::IsKeyPressed(VK_LBUTTON))
        {
            m_selectedBattingPitch = m_pitchWheelHovered;
            RecordQuizAnswer(m_selectedBattingPitch == m_pitchType);
        }
        return;
    }
    if (!UsesAutomaticBattingSelection() && Input::IsKeyPressed(VK_RBUTTON)) {
        m_nineGridChoice = NineGridChoice::Take;
        m_battingSystem.CancelAutomaticSwing();
        return;
    }
    // WASDで隣の枠へ移動。端では止まり、到達まで変更できる。
    if (m_nineGridChoice != NineGridChoice::Take) {
        const int horizontal = static_cast<int>(Input::IsKeyPressed('D')) -
            static_cast<int>(Input::IsKeyPressed('A'));
        const int vertical = static_cast<int>(Input::IsKeyPressed('S')) -
            static_cast<int>(Input::IsKeyPressed('W'));
        m_nineGridColumn = std::clamp(m_nineGridColumn + horizontal, 0, 2);
        m_nineGridRow = std::clamp(m_nineGridRow + vertical, 0, 2);
        if (horizontal != 0 || vertical != 0) ApplyNineGridAim();
    }
    if (UsesAutomaticBattingSelection() || !Input::IsKeyPressed(VK_LBUTTON)) return;
    const int selected=m_pitchWheelHovered;
    if (selected<0) return;
    m_selectedBattingPitch=selected;
    m_wheelClickTime=m_wheelElapsed; // 最後に球種をクリックした時刻で左右へ打ち分ける。
    if (m_nineGridChoice == NineGridChoice::Take) m_nineGridRow = 1;
    m_nineGridChoice = NineGridChoice::Swing;
    ApplyNineGridAim();
}
bool PitchDebugScene::CanChoosePracticePitch() const
{
    return IsNineGridPractice() && m_isPlayerSelectionLocked && !m_isAutoPitchSequenceActive &&
        !m_isPitching && !m_isBattedBallFlying && !m_isWaitingAfterPitch && !IsBatterBoxIntroActive();
}

void PitchDebugScene::UpdateInput(float deltaTime)
{
    if (m_isBatterSelectionActive)
    {
        // 画面左の「右」と画面右の「左」に対応する。
        if (Input::IsKeyPressed(VK_LEFT)) m_isSelectedBatterRightHanded = true;
        if (Input::IsKeyPressed(VK_RIGHT)) m_isSelectedBatterRightHanded = false;
        const bool rightClicked=SelectionUi::Click(SelectionUi::Right());
        const bool leftClicked=SelectionUi::Click(SelectionUi::Left());
        if(rightClicked) m_isSelectedBatterRightHanded=true;
        if(leftClicked) m_isSelectedBatterRightHanded=false;
        if (Input::IsKeyPressed(VK_RETURN) || rightClicked || leftClicked)
        {
            m_isBatterSelectionActive = false;
            m_isPlayerSelectionLocked = true;
            ClearMatchResults();
            BeginAutoPitchSequence();
        }
        return;
    }

    // 手動投球の構え中は球種・照準を固定し、連打による映像の巻き戻しも防ぐ。
    if (!m_pitchMode->UsesRandomPitchSelection() && m_isAutoPitchSequenceActive)
    {
        if (Input::IsKeyPressed('R')) ResetPitch();
        else if (!m_pitchingMachineVisible && Input::IsKeyPressed(VK_SPACE)) StartSelectedPitch();
        return;
    }
    if (CanChoosePracticePitch())
    {
        const size_t count = GetPitchSettingCount();
        for (size_t i = 0; i < count; ++i)
        {
            if (SelectionUi::Click(SelectionUi::PitchChoice(i,count,true)))
            {
                m_pitchType = static_cast<int>(i);
                RefreshKnucklePitchRandomness(GetCurrentPitchSetting());
                ResetRockPhysics();
                PrepareNineGridMarker();
                return;
            }
        }
        if (Input::IsKeyPressed(VK_SPACE) || SelectionUi::Click(SelectionUi::PracticeThrowButton()))
            m_isAutoPitchSequenceActive = true;
        return;
    }
    UpdateNineGridInput(deltaTime);
    if (IsQuiz() && m_isPlayerSelectionLocked) return;
    UpdateMouseMeetCursor();
    const auto previousBattingResult = m_battingSystem.GetResult();
    m_battingSystem.UpdateInput(
        deltaTime,
        m_isPitching && !m_isBattedBallFlying && !m_battingSystem.IsHitStopActive(),
        !UsesMouseMeetCursor());
    if (m_soundEnabled && previousBattingResult != BattingResult::Swinging &&
        m_battingSystem.GetResult() == BattingResult::Swinging) PlayAudio::Cue(false);

    constexpr size_t MAX_DIRECT_SELECT_PITCH_COUNT = 9;
    const size_t selectablePitchCount = (std::min)(GetPitchSettingCount(), MAX_DIRECT_SELECT_PITCH_COUNT);
    // 数字キー1～9で球種を直接選択する。
    for (size_t i = 0; i < selectablePitchCount; ++i)
    {
        if (!m_pitchMode->UsesRandomPitchSelection() &&
            Input::IsKeyPressed(static_cast<int>('1' + i)))
        {
            m_pitchType = static_cast<int>(i);
            ResetPitch();
        }
    }
    // 手動投球シーンだけは従来のB/Nキーを復活させる。
    // Nで次、Bで前の選手へ切り替え、変更後はその選手の先頭球種とリリース位置へ安全にリセットする。
    if (!m_pitchMode->UsesRandomPitchSelection() && Input::IsKeyPressed('N'))
    {
        CyclePlayer(1);
        return;
    }
    if (!m_pitchMode->UsesRandomPitchSelection() && Input::IsKeyPressed('B'))
    {
        CyclePlayer(-1);
        return;
    }

    // A/Sの自動打撃では、打席開始前だけ左右矢印で前後の選手へ切り替える。
    // B/Nは上の手動投球シーン専用なので、自動打撃の選手ロックや矢印操作には影響しない。
    if (CanChangeSelectedPlayer() && (Input::IsKeyPressed(VK_LEFT) || SelectionUi::Click(SelectionUi::Previous())))
    {
        CyclePlayer(-1);
        return;
    }
    if (CanChangeSelectedPlayer() && (Input::IsKeyPressed(VK_RIGHT) || SelectionUi::Click(SelectionUi::Next())))
    {
        CyclePlayer(1);
        return;
    }

    const bool supportsBeginner = !IsQuiz() && m_battingControlMode == BattingControlMode::NineGrid;
    const bool beginnerClicked = supportsBeginner && SelectionUi::Click(SelectionUi::Beginner());
    if (CanChangeSelectedPlayer() && beginnerClicked)
    {
        m_isBeginnerMode = !m_isBeginnerMode;
        return;
    }
    if (CanChangeSelectedPlayer() && (Input::IsKeyPressed(VK_RETURN) ||
        SelectionUi::Click(SelectionUi::Start())))
    {
        if (m_battingControlMode == BattingControlMode::NineGrid)
            m_assets.PreloadPitchVideo(UsesUnderhandPitchVideo());
        m_isBatterSelectionActive = true;
        return;
    }

    // Mキーでスローモーション再生をON/OFFする
    // 物理パラメータは変えず、1フレームで進める時間だけを小さくして縫い目の回転を見やすくする
    if (Input::IsKeyPressed('M') && m_battingControlMode != BattingControlMode::NineGrid)
    {
        m_isSlowMotionEnabled = !m_isSlowMotionEnabled;
    }

    if (Input::IsKeyPressed('T'))
    {
        m_isBattedBallTrailVisible = !m_isBattedBallTrailVisible;
    }

    // 選択中の投手に合わせてリリース位置の左右を決める。
    ApplyCurrentPlayerThrowHand();

    // 1フレームあたりにターゲットを何ピクセル動かすかを表す
    constexpr float TARGET_MOVE_PER_FRAME = 260.0f / 60.0f;
    // 狙い位置がこのフレームで変わったかどうか。予測軌道の作り直しに使う
    bool targetChanged = false;

    // 自動投球中、および打球の飛行・バウンド・転がり中は、矢印キーを完全に無視する
    // この時間帯に照準を変更すると、公開済みの赤い十字や打球物理が入力で書き換わってしまうため
    if (!m_pitchMode->UsesRandomPitchSelection() && !m_isBattedBallFlying)
    {
        if (Input::IsKeyDown(VK_LEFT)) { m_targetOffsetX -= TARGET_MOVE_PER_FRAME; targetChanged = true; }
        if (Input::IsKeyDown(VK_RIGHT)) { m_targetOffsetX += TARGET_MOVE_PER_FRAME; targetChanged = true; }
        if (Input::IsKeyDown(VK_UP)) { m_targetOffsetY -= TARGET_MOVE_PER_FRAME; targetChanged = true; }
        if (Input::IsKeyDown(VK_DOWN)) { m_targetOffsetY += TARGET_MOVE_PER_FRAME; targetChanged = true; }
    }

    if (!m_pitchMode->UsesRandomPitchSelection()) {
        const float maxX = (STRIKE_ZONE_WIDTH_METERS * 0.5f + MANUAL_PITCH_MARGIN_METERS) * TARGET_OFFSET_PIXELS_PER_METER;
        const float maxY = (STRIKE_ZONE_HEIGHT_METERS * 0.5f + MANUAL_PITCH_MARGIN_METERS) * TARGET_OFFSET_PIXELS_PER_METER;
        const float groundY = (STRIKE_ZONE_CENTER_HEIGHT_METERS - BASEBALL_REAL_RADIUS_METERS) * TARGET_OFFSET_PIXELS_PER_METER;
        m_targetOffsetX = std::clamp(m_targetOffsetX, -maxX, maxX);
        m_targetOffsetY = std::clamp(m_targetOffsetY, -maxY, (std::min)(maxY, groundY));
    }
    // 上の入力禁止に加え、将来別経路でtargetChangedが立っても打球中は物理を作り直さない二重ガード
    if (targetChanged && !m_isPitching && !m_isBattedBallFlying)
    {
        m_pitchTimer = 0.0f;
        m_pitchArrivedTimer = 0.0f;
        m_isWaitingAfterPitch = false;
        ResetRockPhysics();
        ResetBatterEyeLookTarget();
    }

    // マシン表示時だけ投球映像のリリースを待つ。
    if (Input::IsKeyPressed(VK_SPACE) &&
        !m_pitchMode->UsesRandomPitchSelection() &&
        !m_isPitching &&
        !m_isBattedBallFlying &&
        !m_battingSystem.IsHitStopActive())
    {
        ResetPitch();
        if (m_pitchingMachineVisible) m_isAutoPitchSequenceActive = true;
        else StartSelectedPitch();
    }
    if (!m_pitchMode->UsesRandomPitchSelection() && Input::IsKeyPressed('R'))
    {
        m_targetOffsetX = 0.0f;
        m_targetOffsetY = 0.0f;
        // BattingSystem::Resetで中央へ戻した後にResetPitchを呼び、タイミング打撃なら新しい打席位置を再抽選する。
        m_battingSystem.Reset();
        ResetPitch();
    }
}

void PitchDebugScene::UpdateAutoPitch(float deltaTime)
{
    if (!m_isAutoPitchSequenceActive ||
        m_isPitching ||
        m_isBattedBallFlying ||
        m_isWaitingAfterPitch)
    {
        return;
    }

    // カウントダウンはスローモーション倍率を掛けず実時間で進める。
    m_autoPitchWaitTimer += (std::max)(deltaTime, 0.0f);
    if (m_autoPitchWaitTimer >= AUTO_PITCH_COUNTDOWN_SECONDS)
    {
        StartSelectedPitch();
    }
}

void PitchDebugScene::RecordCompletedPitchHistory()
{
    if (m_isPredictionOnly || m_isReplayActive || m_pitchHistoryRecorded) return;
    m_pitchHistoryRecorded = true;
    if (m_isPractice || m_isLadder)
    {
        if (m_completedPitchHistory.size() == MATCH_PITCH_LIMIT)
            m_completedPitchHistory.erase(m_completedPitchHistory.begin());
        m_completedPitchHistory.push_back({GetCurrentPitchSetting().name, m_battingSystem.GetResultLabel(), 0});
        return;
    }
    if (m_completedPitchHistory.size() < MATCH_PITCH_LIMIT)
    {
        int points = m_score;
        for (const auto& pitch : m_completedPitchHistory) points -= pitch.points;
        const char* result = m_realBaseballBoardResult != RealBaseballBoardResult::None
            ? RealBaseballBoardRules::GetResultLabel(m_realBaseballBoardResult)
            : m_battingSystem.GetResultLabel();
        m_completedPitchHistory.push_back({GetCurrentPitchSetting().name, result, points});
    }
}

void PitchDebugScene::BeginPitchArrivalWait()
{
    if (m_isWaitingAfterPitch)
    {
        return;
    }

    if (IsQuiz())
    {
        m_pitchArrivedTimer = 0.f;
        m_isWaitingAfterPitch = true;
        return;
    }
    // 捕手が受けた投球、または打球処理が終わった投球は、ここから狙い位置と球種情報を公開する
    // バット接触時はBeginBattedBallFlightでも先に公開するため、代入が重なっても状態は変わりません。
    m_isAutoPitchResultRevealed = true;

    // 野球盤結果がフェンス衝突時に処理済みの場合は、内部フラグにより重複加算されない
    ProcessCompletedPitchForGameState();
    RecordCompletedPitchHistory();
    if (m_pitchMode->UsesRandomPitchSelection())
        m_isPlayerSelectionLocked = m_isLadder || m_isPractice || m_matchPitchNumber < MATCH_PITCH_LIMIT;

    m_pitchArrivedTimer = 0.0f;
    m_isWaitingAfterPitch = true;
}

void PitchDebugScene::UpdatePitchAfterArrival(float deltaTime)
{
    if (!m_isWaitingAfterPitch || m_isPitching)
    {
        return;
    }

    m_pitchArrivedTimer += (std::max)(deltaTime, 0.0f);
    const bool hasVisibleBattedBallResult =
        m_battedBallOutcome != BattedBallOutcome::None ||
        m_realBaseballBoardResult != RealBaseballBoardResult::None;
    const float returnDelay = !hasVisibleBattedBallResult
        ? (std::max)(PITCH_RETURN_DELAY_SECONDS, AT_BAT_END_GROW_SECONDS + AT_BAT_END_HOLD_SECONDS)
        : BATTED_BALL_OUTCOME_DISPLAY_SECONDS;
    if (m_pitchArrivedTimer < returnDelay)
    {
        return;
    }

    if (m_isLadder)
    {
        ContinueLadder();
        return;
    }
    if (m_isPractice || IsQuiz())
    {
        ResetPitch();
        return;
    }

    // 一打席の最後は、終了演出を表示してからリプレイへ進む。
    if (m_pitchMode->UsesRandomPitchSelection() && !m_isPlayerSelectionLocked)
    {
        m_isAtBatEndActive = true;
        m_atBatEndTimer = 0.0f;
        return;
    }

    // 打席が続く投球は、そのままリプレイへ進む。
    if (m_replaySamples.size() >= 2)
    {
        BeginReplay();
    }
    else
    {
        ResetPitch();
    }
}

void PitchDebugScene::ResetReplayRecording()
{
    // 前球の記録と再生状態を完全に消し、次フレームから新しい投球前2秒を保存できるようにする
    m_replaySamples.clear();
    m_replayNetHits.clear();
    m_replayRecordingTimeSeconds = 0.0f;
    m_replayPlaybackTimeSeconds = 0.0f;
    m_replayBatSwingProgress = 0.0f;
    m_replayBattedBallTrailPointCount = 0;
    m_replayIsRightHandedBatter = false;
    m_replayIsRightHandedPitcher =
        m_pitcherThrowHand == PitcherThrowHand::Right;
    m_replayOutcomeTimeSeconds = -1.0f;
    m_isReplayActive = false;
    m_replayCameraMode = ReplayCameraMode::Catcher;
    m_isReplayBroadcastFollowingBall = false;
    m_isReplayHomeRunCameraFrozen = false;
    m_replayHomeRunCameraFreezeTimerSeconds = 0.0f;
    m_replayPitcherCameraYawDegrees = 0.0f;
}

void PitchDebugScene::UpdateReplayPreRoll(float deltaTime)
{
    if (m_isReplayActive ||
        m_isPitching ||
        m_isBattedBallFlying ||
        m_isWaitingAfterPitch ||
        m_battingSystem.IsHitStopActive())
    {
        return;
    }

    // 最初のフレームは時刻0も保存し、投球まで2秒未満でも利用できる範囲を先頭から再生する
    if (m_replaySamples.empty())
    {
        RecordReplaySample(0.0f, false);
    }
    RecordReplaySample((std::max)(deltaTime, 0.0f), false);

    if (m_replayRecordingTimeSeconds <= REPLAY_PRE_ROLL_SECONDS)
    {
        return;
    }

    // 2秒より古いサンプルを捨て、残した全時刻を0始まりへ詰め直すリングバッファ処理
    const float timeToDiscard =
        m_replayRecordingTimeSeconds - REPLAY_PRE_ROLL_SECONDS;
    const auto firstSampleToKeep = std::lower_bound(
        m_replaySamples.begin(),
        m_replaySamples.end(),
        timeToDiscard,
        [](const ReplaySample& sample, float timeSeconds)
        {
            return sample.timeSeconds < timeSeconds;
        });
    m_replaySamples.erase(m_replaySamples.begin(), firstSampleToKeep);

    for (ReplaySample& sample : m_replaySamples)
    {
        sample.timeSeconds -= timeToDiscard;
    }
    m_replayRecordingTimeSeconds -= timeToDiscard;

    // フレーム境界の都合で最古サンプルが0秒より後なら、同じ状態を0秒にも置いて正確に2秒確保する
    if (!m_replaySamples.empty() && m_replaySamples.front().timeSeconds > 0.000001f)
    {
        ReplaySample startSample = m_replaySamples.front();
        startSample.timeSeconds = 0.0f;
        m_replaySamples.insert(m_replaySamples.begin(), startSample);
    }
}

bool PitchDebugScene::UsesUnderhandPitchVideo() const
{
    return std::string_view(GetCurrentPlayerProfile().name) == "TAKAHASHI REI";
}

float PitchDebugScene::GetPitcherVideoTime(float frameRemainderSeconds) const
{
    if (IsBatterBoxIntroActive()) return 0.0f;
    if (m_isReplayActive) return m_replayPitcherVideoTime;
    if (m_isAutoPitchSequenceActive)
        return (m_autoPitchWaitTimer + frameRemainderSeconds) /
            AUTO_PITCH_COUNTDOWN_SECONDS * PITCHER_VIDEO_RELEASE_SECONDS;
    if (m_isPitching || m_hasBattedBallFollowCamera || m_isWaitingAfterPitch)
        return PITCHER_VIDEO_RELEASE_SECONDS + m_pitchTimer +
            (m_hasBattedBallFollowCamera ? m_battedBallFlightTimer : 0.0f);
    return 0.0f;
}

void PitchDebugScene::RecordReplaySample(float advancedTimeSeconds, bool isBattedBall)
{
    if (m_isPredictionOnly) return;
    // 負の時間やリプレイ自身を記録すると時刻順が壊れるため、実プレイ中だけ前進させる
    if (m_isReplayActive)
    {
        return;
    }

    m_replayRecordingTimeSeconds += (std::max)(advancedTimeSeconds, 0.0f);

    ReplaySample sample = {};
    sample.timeSeconds = m_replayRecordingTimeSeconds;
    sample.ballState = m_rockState;
    sample.battedAngularVelocity = m_battedBallParameters.angularVelocity;
    sample.visualSpinAngleRadians = m_rockSpinVisualAngleRadians;
    sample.batSwingProgress = m_battingSystem.GetSwingProgress();
    sample.battedBallTrailPointCount = m_battedBallTrail.size();
    sample.isRightHandedBatter = IsRightHandedBatter();
    sample.isRightHandedPitcher =
        m_pitcherThrowHand == PitcherThrowHand::Right;
    sample.pitcherVideoTime = GetPitcherVideoTime();
    sample.isPitching = m_isPitching;
    sample.isBattedBall = isBattedBall;

    // 同一時刻が続いた場合は末尾を最新状態で上書きし、補間時の0除算を防ぐ
    if (!m_replaySamples.empty() &&
        std::fabs(m_replaySamples.back().timeSeconds - sample.timeSeconds) <= 0.000001f)
    {
        m_replaySamples.back() = sample;
    }
    else
    {
        m_replaySamples.push_back(sample);
    }
}

void PitchDebugScene::BeginReplay()
{
    if (m_replaySamples.size() < 2)
    {
        return;
    }

    // 最初はキャッチャー目線から開始し、通常速度でリプレイを見せる
    m_isReplayActive = true;
    m_replayBlinkTimerSeconds = 0.0f;
    m_isWaitingAfterPitch = false;
    m_replayPlaybackTimeSeconds = 0.0f;
    m_replayCameraMode = ReplayCameraMode::Catcher;
    m_isReplayBroadcastFollowingBall = false;
    m_isSlowMotionEnabled = false;
    // 最初のサンプルから投手・打者の左右を先に復元し、その値でリプレイカメラ位置を決める
    ApplyReplaySample(0.0f);
    ResetReplayCameraState();
    ApplyReplayCamera(0.0f);
}

void PitchDebugScene::UpdateReplay(float deltaTime)
{
    if (Input::IsKeyPressed(VK_RETURN) || Input::IsKeyPressed(VK_LBUTTON))
    {
        m_isSlowMotionEnabled = false;
        // 打席終了後は選手選択へ、打席継続中は同じ選手の次球準備へ戻る。
        ResetPitch();
        ApplyDebugCamera(0.0f);
        return;
    }

    // 再生速度や映像ループに影響されず、実時間で点滅する。
    m_replayBlinkTimerSeconds = std::fmod(
        m_replayBlinkTimerSeconds + (std::max)(deltaTime, 0.0f),
        REPLAY_BLINK_INTERVAL_SECONDS * 2.0f);

    // リプレイ中のMキーは物理設定ではなく、記録時刻を進める倍率だけを切り替える
    if (Input::IsKeyPressed('M'))
    {
        m_isSlowMotionEnabled = !m_isSlowMotionEnabled;
    }

    if (m_replaySamples.size() < 2)
    {
        ResetPitch();
        return;
    }

    const float recordedDuration = (std::max)(m_replaySamples.back().timeSeconds, 0.001f);
    const float viewDuration = recordedDuration + REPLAY_END_HOLD_SECONDS;
    const float playbackScale = m_isSlowMotionEnabled ? REPLAY_SLOW_PLAYBACK_SCALE : 1.0f;
    const float previousTime=m_replayPlaybackTimeSeconds;
    m_replayPlaybackTimeSeconds +=
        (std::max)(deltaTime, 0.0f) * playbackScale;

    const bool isHomeRunReplay =
        m_battedBallOutcome == BattedBallOutcome::HomeRun ||
        m_realBaseballBoardResult == RealBaseballBoardResult::HomeRun;

    // ホームラン以外は従来どおり、映像1本を最後まで見せるたびに2つのカメラを交互にする
    // ホームランだけは、この後でフェンスとの位置関係を使って切り替えるため時間切り替えを行わない
    while (!isHomeRunReplay && m_replayPlaybackTimeSeconds >= viewDuration)
    {
        m_replayPlaybackTimeSeconds -= viewDuration;
        m_replayCameraMode = (m_replayCameraMode == ReplayCameraMode::Catcher)
            ? ReplayCameraMode::PitcherHigh
            : ReplayCameraMode::Catcher;
        ResetReplayCameraState();
    }

    // 最後の0.8秒は最終位置を保持し、結果や捕球・着地を読み取れるようにする
    const float sampleTime = (std::min)(m_replayPlaybackTimeSeconds, recordedDuration);
    const float from=m_replayPlaybackTimeSeconds<previousTime ? -1.f : previousTime;
    for (const auto& hit : m_replayNetHits)
        if (from<hit.time && hit.time<=sampleTime) m_centerActivity.HitNet(hit.point,hit.normal,hit.velocity);
    ApplyReplaySample(sampleTime);
    ApplyReplayCamera(deltaTime);

    if (isHomeRunReplay)
    {
        if (m_replayCameraMode == ReplayCameraMode::Catcher)
        {
            // 捕手からボール上端までの視線もフェンスに遮られたら、投手後方映像を先頭から再生する
            if (IsReplayBallOccludedByFenceFromCatcher())
            {
                m_replayPlaybackTimeSeconds = 0.0f;
                m_replayCameraMode = ReplayCameraMode::PitcherHigh;
                ApplyReplaySample(0.0f);
                ResetReplayCameraState();
                ApplyReplayCamera(0.0f);
            }
        }
        else
        {
            // 投手後方カメラではフェンス越えの瞬間まで通常のカメラワークを行い、越えた位置で画角を固定する
            if (!m_isReplayHomeRunCameraFrozen && IsReplayBallBeyondFence())
            {
                // 追従中の位置を直接止めず、フェンスが見える少し手前の専用構図へ移してから固定する
                SetReplayHomeRunFenceCameraView();
                m_isReplayHomeRunCameraFrozen = true;
                m_replayHomeRunCameraFreezeTimerSeconds = 0.0f;
            }

            if (m_isReplayHomeRunCameraFrozen)
            {
                // スロー再生中でも「固定して2秒」は実時間の2秒とし、待たされすぎない切り替えにする
                m_replayHomeRunCameraFreezeTimerSeconds +=
                    (std::max)(deltaTime, 0.0f);
                if (m_replayHomeRunCameraFreezeTimerSeconds >=
                    REPLAY_HOME_RUN_CAMERA_FREEZE_SECONDS)
                {
                    m_replayPlaybackTimeSeconds = 0.0f;
                    m_replayCameraMode = ReplayCameraMode::Catcher;
                    ApplyReplaySample(0.0f);
                    ResetReplayCameraState();
                    ApplyReplayCamera(0.0f);
                }
            }
        }
    }

    m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);
}

void PitchDebugScene::ApplyReplaySample(float playbackTimeSeconds)
{
    if (m_replaySamples.empty())
    {
        return;
    }

    const float clampedTime = std::clamp(
        playbackTimeSeconds,
        m_replaySamples.front().timeSeconds,
        m_replaySamples.back().timeSeconds);
    const auto upper = std::lower_bound(
        m_replaySamples.begin(),
        m_replaySamples.end(),
        clampedTime,
        [](const ReplaySample& sample, float timeSeconds)
        {
            return sample.timeSeconds < timeSeconds;
        });

    if (upper == m_replaySamples.begin())
    {
        const ReplaySample& sample = *upper;
        m_replayPitcherVideoTime = sample.pitcherVideoTime;
        m_rockState = sample.ballState;
        m_battedBallParameters.angularVelocity = sample.battedAngularVelocity;
        m_rockSpinVisualAngleRadians = sample.visualSpinAngleRadians;
        m_replayBatSwingProgress = sample.batSwingProgress;
        m_replayBattedBallTrailPointCount = sample.battedBallTrailPointCount;
        m_replayIsRightHandedBatter = sample.isRightHandedBatter;
        m_replayIsRightHandedPitcher = sample.isRightHandedPitcher;
        m_isPitching = sample.isPitching;
        m_isBattedBallFlying = sample.isBattedBall;
        return;
    }

    if (upper == m_replaySamples.end())
    {
        const ReplaySample& sample = m_replaySamples.back();
        m_replayPitcherVideoTime = sample.pitcherVideoTime;
        m_rockState = sample.ballState;
        m_battedBallParameters.angularVelocity = sample.battedAngularVelocity;
        m_rockSpinVisualAngleRadians = sample.visualSpinAngleRadians;
        m_replayBatSwingProgress = sample.batSwingProgress;
        m_replayBattedBallTrailPointCount = sample.battedBallTrailPointCount;
        m_replayIsRightHandedBatter = sample.isRightHandedBatter;
        m_replayIsRightHandedPitcher = sample.isRightHandedPitcher;
        m_isPitching = sample.isPitching;
        m_isBattedBallFlying = sample.isBattedBall;
        return;
    }

    const ReplaySample& next = *upper;
    const ReplaySample& previous = *(upper - 1);
    const float sampleDuration = (std::max)(next.timeSeconds - previous.timeSeconds, 0.000001f);
    const float ratio = std::clamp(
        (clampedTime - previous.timeSeconds) / sampleDuration,
        0.0f,
        1.0f);

    m_replayPitcherVideoTime = previous.pitcherVideoTime +
        (next.pitcherVideoTime - previous.pitcherVideoTime) * ratio;

    // 位置・速度・打球回転軸を補間し、記録が60FPSでもカメラ上では滑らかに動かす
    m_rockState.position = LerpVector3(previous.ballState.position, next.ballState.position, ratio);
    m_rockState.velocity = LerpVector3(previous.ballState.velocity, next.ballState.velocity, ratio);
    m_battedBallParameters.angularVelocity = LerpVector3(
        previous.battedAngularVelocity,
        next.battedAngularVelocity,
        ratio);

    // 回転角は累積値を保存しているので、高回転でも補間時に回転方向が反転しない。
    m_rockSpinVisualAngleRadians = previous.visualSpinAngleRadians +
        (next.visualSpinAngleRadians - previous.visualSpinAngleRadians) * ratio;

    // バットは0～1の連続値なので線形補間し、記録フレーム間でもスイングが滑らかに見えるようにする
    m_replayBatSwingProgress = std::clamp(
        previous.batSwingProgress +
            (next.batSwingProgress - previous.batSwingProgress) * ratio,
        0.0f,
        1.0f);

    // 接触フレームまでは投球、その時刻以降は打球として回転軸と描画分岐を切り替える
    const ReplaySample& stateSample = (ratio >= 0.999f) ? next : previous;
    // 打者・投手の左右は補間できない離散状態なので、ボール状態と同じサンプルからそのまま復元する
    m_replayBattedBallTrailPointCount = stateSample.battedBallTrailPointCount;
    m_replayIsRightHandedBatter = stateSample.isRightHandedBatter;
    m_replayIsRightHandedPitcher = stateSample.isRightHandedPitcher;
    m_isPitching = stateSample.isPitching;
    m_isBattedBallFlying = stateSample.isBattedBall;
}

void PitchDebugScene::UpdateStrikeout(float deltaTime)
{
    if (m_showMatchResults) { UpdateMatchResults(); return; }
    if (m_isAtBatEndActive)
    {
        m_atBatEndTimer += deltaTime;
        if (m_atBatEndTimer >= AT_BAT_END_GROW_SECONDS + AT_BAT_END_HOLD_SECONDS)
        {
            m_isAtBatEndActive = false;
            m_showMatchResults = true;
        }
        return;
    }
    m_strikeoutFlashTime = (std::max)(0.0f, m_strikeoutFlashTime - deltaTime);
    if (CanChangeSelectedPlayer())
    {
        if (Input::IsKeyPressed(VK_LEFT) || SelectionUi::Click(SelectionUi::Previous())) CyclePlayer(-1);
        else if (Input::IsKeyPressed(VK_RIGHT) || SelectionUi::Click(SelectionUi::Next())) CyclePlayer(1);
        else if (Input::IsKeyPressed(VK_RETURN) || SelectionUi::Click(SelectionUi::Start()))
            m_isPlayerSelectionLocked = true;
        return;
    }
    if (m_isAutoPitchSequenceActive) UpdateAutoPitch(deltaTime);
    if (m_isPitching) { UpdateStrikeoutBall(deltaTime); return; }
    if (m_isAutoPitchSequenceActive) return;

    const size_t pitchCount = GetPitchSettingCount();
    for (size_t i = 0; i < pitchCount; ++i)
    {
        if (SelectionUi::Click(SelectionUi::StrikeoutPitchOption(i,pitchCount)))
        {
            m_pitchType = static_cast<int>(i);
            ResetPitch();
            break;
        }
    }
    const float previousX = m_targetOffsetX, previousY = m_targetOffsetY;
    const float step = 230.0f*deltaTime;
    MoveStrikeoutAim(step*(Input::IsKeyDown('D')-Input::IsKeyDown('A')),
        step*(Input::IsKeyDown('S')-Input::IsKeyDown('W')));
    if (m_isPractice && (previousX != m_targetOffsetX || previousY != m_targetOffsetY)) ResetRockPhysics();
    if (Input::IsKeyPressed('R'))
    {
        m_strikeoutHit.fill(false);
        m_strikeoutFlashTime = 0;
        ClearMatchResults();
        CenterStrikeoutAim();
        ResetPitch();
    }
    if (CanStartStrikeoutPitch() &&
        (Input::IsKeyPressed(VK_SPACE) || SelectionUi::Click(SelectionUi::StrikeoutThrowButton())))
    {
        if (!m_isPractice) ResetPitch();
        m_strikeoutPitchPoints = 0;
        m_strikeoutPanelMask = 0;
        m_isAutoPitchSequenceActive = true;
    }
}

bool PitchDebugScene::CanStartStrikeoutPitch() const
{
    return m_isPlayerSelectionLocked && !m_isAutoPitchSequenceActive && !m_isPitching &&
        !m_isAtBatEndActive && !m_showMatchResults && (m_isPractice || m_matchPitchNumber < STRIKEOUT_PITCH_LIMIT);
}

void PitchDebugScene::MoveStrikeoutAim(float horizontalPixels, float verticalPixels)
{
    m_targetOffsetX = std::clamp(m_targetOffsetX + horizontalPixels,
        -STRIKEOUT_AIM_LEFT_METERS * TARGET_OFFSET_PIXELS_PER_METER,
        STRIKEOUT_AIM_RIGHT_METERS * TARGET_OFFSET_PIXELS_PER_METER);
    // 照準の画面座標では下が正なので、上限の高さが Y の最小値になる。
    m_targetOffsetY = std::clamp(m_targetOffsetY + verticalPixels,
        (STRIKE_ZONE_CENTER_HEIGHT_METERS - STRIKEOUT_AIM_MAX_HEIGHT_METERS) * TARGET_OFFSET_PIXELS_PER_METER,
        (STRIKE_ZONE_CENTER_HEIGHT_METERS - STRIKEOUT_AIM_MIN_HEIGHT_METERS) * TARGET_OFFSET_PIXELS_PER_METER);
}

void PitchDebugScene::CenterStrikeoutAim()
{
    m_targetOffsetX = 0.0f;
    m_targetOffsetY = (STRIKE_ZONE_CENTER_HEIGHT_METERS - StrikeoutBoard::CenterHeight) *
        TARGET_OFFSET_PIXELS_PER_METER;
}

bool PitchDebugScene::ScoreStrikeoutPanels(unsigned panelMask)
{
    if (!panelMask || m_strikeoutPanelMask) return false;
    m_strikeoutPanelMask = panelMask;
    for (int i = 0; i < StrikeoutBoard::PanelCount; ++i)
    {
        if (!(panelMask & (1u << i))) continue;
        m_strikeoutHit[i] = true;
        m_strikeoutPitchPoints += i + 1;
    }
    m_strikeoutFlashTime = STRIKEOUT_FLASH;
    const bool straight = std::strstr(GetCurrentPitchSetting().name, "FAST") != nullptr;
    if (!straight) m_strikeoutPitchPoints += 5;
    m_score += m_strikeoutPitchPoints;
    return true;
}

bool PitchDebugScene::HasClearedStrikeoutBoard() const
{
    return std::all_of(m_strikeoutHit.begin(), m_strikeoutHit.end(), [](bool hit) { return hit; });
}

void PitchDebugScene::UpdateBall(float deltaTime)
{
    // 現在は3DのRK4物理更新側で投球時間を進めている
    (void)deltaTime;
}

void PitchDebugScene::ClearMatchResults()
{
    m_ladderPitcherIntroRemaining = 0.f;
    m_showMatchResults = false;
    m_quizCorrectCount = 0;
    m_quizPitchShown = false;
    m_quizFeedbackSeconds = 0.f;
    m_matchPitchNumber = 0;
    m_completedPitchHistory.clear();
    m_score = 0;
    m_ballCount = m_strikeCount = m_outCount = 0;
    m_occupiedBases = {};
    m_isSideChangePending = false;
}

void PitchDebugScene::GoBack()
{
    if (!m_isStrikeout && !m_pitchMode->UsesRandomPitchSelection())
    {
        ChangeToTitleScene(TitleMenu::Main, 1);
        return;
    }
    if (!m_showMatchResults && CanChangeSelectedPlayer())
    {
        if (m_isLadder) ChangeToTitleScene(TitleMenu::LadderSpeed, int(m_isRealSpeedMode));
        else if (IsQuiz()) ChangeToTitleScene(TitleMenu::Quiz, IsZoneQuiz() ? 1 : 0);
        else if (m_isPractice) ChangeToTitleScene(TitleMenu::Practice, m_isStrikeout ? 2 : int(m_isRealSpeedMode));
        else if (m_isStrikeout) ChangeToTitleScene(TitleMenu::Games, 1);
        else ChangeToTitleScene(TitleMenu::BattingSpeed, int(m_isRealSpeedMode));
        return;
    }
    if (m_isBatterSelectionActive)
    {
        m_isBatterSelectionActive = false;
        return;
    }
    if (m_isStrikeout) StrikeoutAudio::Stop();
    else PlayAudio::Stop();
    const bool backToBatter = !m_isPractice && !m_isStrikeout && !m_showMatchResults;
    RestartMatch(m_showMatchResults);
    m_isBatterSelectionActive = backToBatter;
}

void PitchDebugScene::UpdateMatchResults()
{
    if (SelectionUi::Click(SelectionUi::ResultAction(0)))
    {
        ChangeToTitleScene();
        return;
    }
    const bool retry = SelectionUi::Click(SelectionUi::ResultAction(2));
    if (!retry && !SelectionUi::Click(SelectionUi::ResultAction(1))) return;
    RestartMatch(retry);
}

void PitchDebugScene::RestartMatch(bool retry)
{
    if (m_isLadder) BuildLadder();
    ClearMatchResults();
    if (m_isStrikeout)
    {
        m_strikeoutHit.fill(false);
        m_strikeoutFlashTime = 0;
        m_isPlayerSelectionLocked = retry;
        CenterStrikeoutAim();
        ResetPitch();
        return;
    }
    m_isPlayerSelectionLocked = retry;
    m_isSlowMotionEnabled = false;
    ResetPitch();
    if (!retry) ApplyDebugCamera(0.0f);
}

void PitchDebugScene::ResetPitch()
{
    m_centerActivity.currentPlayerBall = BattingCenterActivity::MAX_GROUND_BALLS;
    m_batterBoxIntroRemainingSeconds = 0.0f;
    if (m_isStrikeout) MoveStrikeoutAim(0.0f, 0.0f);
    m_releaseReturnRemaining = 0.0f;
    m_pitchSpinCloseUpRemainingSeconds = 0.0f;
    m_canSkipAfterFarWall = false;
    m_skipFinalReplay = false;
    m_releaseCameraRemainingSeconds = 0.0f;
    m_isReleaseCameraActive = false;
    GetCamera().SetFieldOfView(42.0f);
    m_isAtBatEndActive = false;
    m_atBatEndTimer = 0.0f;
    m_isBatterSelectionActive = false;
    m_pitchEffectTrail.clear();
    m_homeRunCelebrationStarted = false;
    m_homeRunCalledAtContact = false;
    m_homeRunCelebrationAge = 10.0f;
    m_homeRunReplayEventTime = -1.0f;
    m_contactFeedbackAge = 10.0f;
    // 手動リセット、タイトル復帰、リプレイ終了のどこから呼ばれても前球の記録を残さない
    ResetReplayRecording();

    m_pitchTimer = 0.0f;
    m_isPitching = false;
    // リセット・次球・選手変更に前球のスローを持ち越さない。
    m_releaseSlowMotionRemainingSeconds = 0.0f;
    m_releaseSlowMotionFrameScale = 1.0f;
    m_nineGridChoice = NineGridChoice::Undecided;
    m_autoSwingContactTimeSeconds = 0.0f;
    m_nineGridColumn = 1;
    m_nineGridRow = 1;
    if (m_battingControlMode == BattingControlMode::NineGrid) ApplyNineGridAim();
    m_autoPitchWaitTimer = 0.0f;
    m_isAutoPitchSequenceActive = false;

    // 次の投球準備へ戻った時点で、前球の狙い位置と球種情報をもう一度非公開にする
    m_isAutoPitchResultRevealed = false;
    m_pitchArrivedTimer = 0.0f;
    m_isWaitingAfterPitch = false;
    m_isBattedBallFlying = false;
    m_battedBallFlightTimer = 0.0f;
    m_battedBallTrail.clear();
    ClearBattedBallOutcome();
    m_battingSystem.BeginPitch();

    // 選手変更が許可されている状態は、前の一打席が終了して次打席へ移ったことを表す。
    // 打席中のボール・ストライク・ファウルではロックが残るため、カーソル位置も同じまま維持される。
    if (!m_isPlayerSelectionLocked)
    {
        RandomizeTimingBattingAimForNextAtBat();
    }

    // リセットや球種変更では、ナックルの「今回だけのズレ」を一度捨てる
    // 直後のResetRockPhysics内で、選択中の球種がナックルならプレビュー用に1回だけ作り直す
    if (!IsZoneQuiz() || !m_quizPitchShown) ClearKnucklePitchRandomness();
    ResetRockPhysics();
    ResetBatterEyeLookTarget();
    // 打席継続中だけ次球を準備する。未選択・打席終了後はEnter確定を待つ。
    if (m_pitchMode->UsesRandomPitchSelection() && m_isPlayerSelectionLocked)
    {
        BeginAutoPitchSequence();
    }
}
}
