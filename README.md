# オールスター・バッティング

投手の球種とコースを読み、10球で看板を狙う3Dバッティングゲームです。

## ビルド方法

1. Windows 64ビット環境で Visual Studio 2022 の「C++ によるデスクトップ開発」、MSVC v143、Windows SDK を用意します。
2. EmploymentWork.sln を開き、Release / x64 を選んでビルドします。
3. x64/Release/EmploymentWork.exe を起動します。Direct3D 11 対応の環境が必要です。

## 遊び方

通常の打撃では、WASDキーで9マスの打撃枠を動かし、左クリックで球種を選択します。初心者モードでは球種の選択とスイングが自動になります。

## 主な実装

- [ボールの軌道計算](EmploymentWork/Pitch/BallPhysics.cpp)
- [打撃判定](EmploymentWork/Pitch/BattingSystem.cpp)
- [投球と打撃の進行](EmploymentWork/Pitch/PitchDebugSceneSimulation.cpp)
- [画面表示](EmploymentWork/Pitch/PitchDebugSceneHud.cpp)

## 素材

提出用の投手アニメーションとボール・バットのモデルは図形から生成しました。[ストラックアウトの効果音と出典](EmploymentWork/Assets/Audio/strikeout-credits.md)も収録しています。
