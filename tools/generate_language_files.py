#!/usr/bin/env python3
"""Generate equivalent GameYob language files in all supported formats."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from xml.sax.saxutils import escape, quoteattr


ENGLISH_KEYS = (
    "ROM", "Settings", "Display", "GB Modes", "Debug", "Sound Channels",
    "Linking", "Exit", "Reset", "State Slot", "Save State", "Load State",
    "Delete State", "Quit to Launcher", "Exit without saving", "Suspend",
    "Button Mapping", "Manage Cheats", "Language", "Select Language File",
    "Rumble Pak", "GB Camera", "Console Output", "GB Printer", "Autosaving",
    "Save Settings", "Game Screen", "Single Screen", "Touch Menu", "Scaling", "Vertical Pan", "Scale Filter",
    "SGB Borders", "Custom Border", "Select Border", "Select GBC BIOS",
    "GBC Bios", "Detect GBA",
    "GBC Mode", "SGB Mode", "Wait for Vblank", "Hblank", "Window", "Sound",
    "Sound Timing Fix", "Audio Status", "ROM Info", "Version Info", "Channel 1", "Channel 2",
    "Channel 3", "Channel 4", "Wireless Link", "Local Link", "Swap Focus",
    "End Local Link", "P2 save failed. Try again.",
    "Off", "On", "Low", "Mid", "High", "Inner", "Outer", "Time", "FPS+Time",
    "Top", "Center", "Bottom", "Aspect", "Full", "GB Only", "If Needed", "Prefer GBC",
    "Prefer SGB", "English", "Custom", "Saving SRAM...", "Saving state...",
    "No cheats found!", "Saving settings...", "Settings saved.", "Saving state...",
    "State saved.", "Loading state...", "Error opening gameyob.ini.",
    "Error opening file for writing.", "State doesn't exist.",
    "Error writing file.", "State path too long.", "Check .yt* and .yb* files.",
    "SRAM save failed. Retry exit.",
    "SRAM save failed. Retry save.",
    "Switch to P1 for states.",
    "Cannot open save file.", "A: Retry   B: Choose ROM",
    "Save failed. Setting unchanged.", "SRAM save failed. Retry link.",
    "SGB requires the same ROM.",
    "State is incompatible.", "Language loaded.", "Invalid language file.",
    "Press Y to exit", "Cheat Menu", "Config:", "Button", "Function",
    "Press X to make a new config.", "Press Y to delete this config.",
    "As Host", "As Client", "Cable Link", "SGB Multiplayer",
    "Waiting for client...", "Waiting for host...", "Press B to give up.",
    "Found client.", "Found host.", "Couldn't find client.", "Couldn't find host.",
    "Link failed.", "Starting link.", "Connection lost.",
    "Press A to connect, B to cancel.", "Connection handshake failed.",
    "Connected to host.", "Connection cancelled.", "Host ROM:", "Filename:",
    "Link Type:", "ROM Title:", "Cartridge type:", "ROM Size:", "RAM Size:",
    "Please restart GameYob.", "Error opening border.", "Invalid border image.",
    "Waiting for room...", "Searching for rooms...", "Room found.",
    "No room found.", "Network unavailable.", "Disconnected.",
    "Language template could not be created.", "Local link started.",
    "GBC BIOS selected. Reset the game to apply it.",
    "Invalid GBC BIOS file."
)


JA = {
    "Settings": "設定", "Display": "画面", "GB Modes": "GBモード",
    "Debug": "デバッグ", "Sound Channels": "音声チャンネル", "Linking": "通信",
    "Exit": "終了", "Reset": "リセット", "State Slot": "ステート番号",
    "Save State": "ステート保存", "Load State": "ステート読込",
    "Delete State": "ステート削除", "Quit to Launcher": "ランチャーへ戻る",
    "Exit without saving": "保存せず終了", "Suspend": "中断",
    "Button Mapping": "ボタン設定", "Manage Cheats": "チート管理",
    "Language": "言語", "Select Language File": "言語ファイル選択",
    "Rumble Pak": "振動パック", "GB Camera": "GBカメラ",
    "Console Output": "情報表示", "GB Printer": "GBプリンター",
    "Autosaving": "自動保存", "Save Settings": "設定を保存",
    "Game Screen": "ゲーム画面", "Single Screen": "単画面", "Touch Menu": "タッチメニュー",
    "Scaling": "拡大", "Vertical Pan": "縦位置", "Scale Filter": "補間", "SGB Borders": "SGBボーダー",
    "Custom Border": "カスタム枠", "Select Border": "枠を選択",
    "Select GBC BIOS": "GBC BIOSを選択",
    "GBC Bios": "GBC BIOS", "Detect GBA": "GBA検出", "GBC Mode": "GBCモード",
    "SGB Mode": "SGBモード", "Wait for Vblank": "VBlank待機",
    "Hblank": "HBlank", "Window": "ウィンドウ", "Sound": "サウンド",
    "Sound Timing Fix": "音声同期補正", "Audio Status": "音声状態", "ROM Info": "ROM情報",
    "Version Info": "バージョン情報", "Channel 1": "チャンネル1",
    "Channel 2": "チャンネル2", "Channel 3": "チャンネル3",
    "Channel 4": "チャンネル4", "Wireless Link": "無線通信",
    "Local Link": "本体内通信", "Swap Focus": "操作を切替",
    "End Local Link": "本体内通信を終了", "P2 save failed. Try again.": "2P保存失敗。終了を再試行",
    "Off": "切", "On": "入", "Low": "弱", "Mid": "中", "High": "強",
    "Inner": "内側", "Outer": "外側", "Time": "時刻", "Top": "上",
    "Center": "中央", "Bottom": "下", "Aspect": "比率", "Full": "全画面", "GB Only": "GBのみ",
    "If Needed": "必要時", "Prefer GBC": "GBC優先", "Prefer SGB": "SGB優先",
    "English": "英語", "Custom": "カスタム", "Saving SRAM...": "SRAMを保存中…",
    "Saving state...": "ステートを保存中…", "No cheats found!": "チートがありません",
    "Saving settings...": "設定を保存中…", "Settings saved.": "設定を保存しました",
    "State saved.": "ステートを保存しました", "Loading state...": "ステート読込中…",
    "Error opening gameyob.ini.": "gameyob.iniを開けません",
    "Error opening file for writing.": "書き込み用ファイルを開けません",
    "Error writing file.": "ファイル書き込み失敗",
    "State path too long.": "保存パスが長すぎます",
    "Check .yt* and .yb* files.": ".yt* と .yb* を確認ください",
    "SRAM save failed. Retry exit.": "SRAM保存失敗。終了を再試行",
    "SRAM save failed. Retry save.": "SRAM保存失敗。保存を再試行",
    "Switch to P1 for states.": "ステート操作は1Pに切替",
    "Cannot open save file.": "セーブを開けません",
    "A: Retry   B: Choose ROM": "A: 再試行  B: ROM選択",
    "Save failed. Setting unchanged.": "保存失敗。設定は変更なし",
    "SRAM save failed. Retry link.": "保存失敗。リンクを再試行",
    "SGB requires the same ROM.": "SGBには同じROMが必要です",
    "State doesn't exist.": "ステートがありません", "State is incompatible.": "互換性のないステートです",
    "Language loaded.": "言語を読み込みました", "Invalid language file.": "言語ファイルが不正です",
    "Press Y to exit": "Yで終了", "Cheat Menu": "チートメニュー",
    "Config:": "設定:", "Button": "ボタン", "Function": "機能",
    "Press X to make a new config.": "Xで新しい設定を作成",
    "Press Y to delete this config.": "Yでこの設定を削除",
    "As Host": "ホスト", "As Client": "クライアント", "Cable Link": "通信ケーブル",
    "SGB Multiplayer": "SGBマルチプレイ", "Waiting for client...": "クライアント待機中…",
    "Waiting for host...": "ホスト待機中…", "Press B to give up.": "Bで中止",
    "Found client.": "クライアントを検出", "Found host.": "ホストを検出",
    "Couldn't find client.": "クライアントが見つかりません",
    "Couldn't find host.": "ホストが見つかりません", "Link failed.": "通信に失敗しました",
    "Starting link.": "通信を開始します", "Connection lost.": "接続が切れました",
    "Press A to connect, B to cancel.": "Aで接続、Bで取消",
    "Connection handshake failed.": "接続確認に失敗しました",
    "Connected to host.": "ホストに接続しました", "Connection cancelled.": "接続を取り消しました",
    "Host ROM:": "ホストROM:", "Filename:": "ファイル名:", "Link Type:": "通信方式:",
    "ROM Title:": "ROMタイトル:", "Cartridge type:": "カートリッジ種別:",
    "ROM Size:": "ROM容量:", "RAM Size:": "RAM容量:",
    "Please restart GameYob.": "GameYobを再起動してください",
    "Error opening border.": "ボーダーを開けません", "Invalid border image.": "不正なボーダー画像です",
    "Waiting for room...": "ルーム待機中…", "Searching for rooms...": "ルーム検索中…",
    "Room found.": "ルームを検出", "No room found.": "ルームが見つかりません",
    "Network unavailable.": "ネットワークを利用できません", "Disconnected.": "切断しました",
    "Language template could not be created.": "言語テンプレートを作成できません",
    "Local link started.": "本体内通信を開始しました",
    "GBC BIOS selected. Reset the game to apply it.": "GBC BIOSを選択しました。ゲームをリセットすると適用されます",
    "Invalid GBC BIOS file.": "GBC BIOSファイルが不正です"
}


KO = {
    "Settings": "설정", "Display": "화면", "GB Modes": "GB 모드", "Debug": "디버그",
    "Sound Channels": "사운드 채널", "Linking": "통신", "Exit": "종료", "Reset": "초기화",
    "State Slot": "상태 슬롯", "Save State": "상태 저장", "Load State": "상태 불러오기",
    "Delete State": "상태 삭제", "Quit to Launcher": "런처로 나가기",
    "Exit without saving": "저장 없이 종료", "Suspend": "중단 저장",
    "Button Mapping": "버튼 설정", "Manage Cheats": "치트 관리", "Language": "언어",
    "Select Language File": "언어 파일 선택", "Rumble Pak": "진동 팩",
    "GB Camera": "GB 카메라", "Console Output": "정보 표시", "GB Printer": "GB 프린터",
    "Autosaving": "자동 저장", "Save Settings": "설정 저장", "Game Screen": "게임 화면",
    "Single Screen": "한 화면", "Touch Menu": "터치 메뉴", "Scaling": "화면 확대", "Vertical Pan": "세로 위치", "Scale Filter": "확대 필터",
    "SGB Borders": "SGB 보더", "Custom Border": "사용자 보더", "Select Border": "보더 선택",
    "Select GBC BIOS": "GBC BIOS 선택",
    "GBC Bios": "GBC BIOS", "Detect GBA": "GBA 감지", "GBC Mode": "GBC 모드",
    "SGB Mode": "SGB 모드", "Wait for Vblank": "VBlank 대기", "Hblank": "HBlank",
    "Window": "윈도우", "Sound": "사운드", "Sound Timing Fix": "사운드 동기화",
    "Audio Status": "사운드 상태",
    "ROM Info": "ROM 정보", "Version Info": "버전 정보", "Channel 1": "채널 1",
    "Channel 2": "채널 2", "Channel 3": "채널 3", "Channel 4": "채널 4",
    "Wireless Link": "무선 링크", "Local Link": "로컬 링크", "Swap Focus": "조작 전환",
    "End Local Link": "로컬 링크 종료", "P2 save failed. Try again.": "2P 저장 실패. 종료 재시도",
    "Off": "끔", "On": "켬", "Low": "약", "Mid": "중", "High": "강",
    "Inner": "안쪽", "Outer": "바깥쪽", "Time": "시간", "Top": "위",
    "Center": "가운데", "Bottom": "아래", "Aspect": "비율", "Full": "전체", "GB Only": "GB만",
    "If Needed": "필요할 때", "Prefer GBC": "GBC 우선", "Prefer SGB": "SGB 우선",
    "English": "영어", "Custom": "사용자", "Saving SRAM...": "SRAM 저장 중…",
    "Saving state...": "상태 저장 중…", "No cheats found!": "치트가 없습니다",
    "Saving settings...": "설정 저장 중…", "Settings saved.": "설정을 저장했습니다",
    "State saved.": "상태를 저장했습니다", "Loading state...": "상태 불러오는 중…",
    "Error opening gameyob.ini.": "gameyob.ini를 열 수 없습니다",
    "Error opening file for writing.": "쓰기 파일을 열 수 없습니다",
    "Error writing file.": "파일 쓰기 실패",
    "State path too long.": "저장 경로가 너무 깁니다",
    "Check .yt* and .yb* files.": ".yt* 및 .yb* 파일 확인 필요",
    "SRAM save failed. Retry exit.": "저장 실패. 종료를 재시도하세요",
    "SRAM save failed. Retry save.": "저장 실패. 다시 저장하세요",
    "Switch to P1 for states.": "1P로 전환 후 사용하세요",
    "Cannot open save file.": "세이브 파일을 열 수 없습니다",
    "A: Retry   B: Choose ROM": "A: 재시도  B: ROM 선택",
    "Save failed. Setting unchanged.": "저장 실패. 기존 설정 유지",
    "SRAM save failed. Retry link.": "저장 실패. 링크를 재시도하세요",
    "SGB requires the same ROM.": "SGB는 동일한 ROM이 필요합니다",
    "State doesn't exist.": "저장 상태가 없습니다", "State is incompatible.": "호환되지 않는 저장 상태입니다",
    "Language loaded.": "언어를 불러왔습니다", "Invalid language file.": "올바르지 않은 언어 파일입니다",
    "Press Y to exit": "Y를 눌러 종료", "Cheat Menu": "치트 메뉴", "Config:": "설정:",
    "Button": "버튼", "Function": "기능", "Press X to make a new config.": "X: 새 설정 만들기",
    "Press Y to delete this config.": "Y: 이 설정 삭제", "As Host": "호스트로",
    "As Client": "클라이언트로", "Cable Link": "링크 케이블", "SGB Multiplayer": "SGB 멀티플레이",
    "Waiting for client...": "클라이언트 기다리는 중…", "Waiting for host...": "호스트 기다리는 중…",
    "Press B to give up.": "B를 눌러 취소", "Found client.": "클라이언트를 찾았습니다",
    "Found host.": "호스트를 찾았습니다", "Couldn't find client.": "클라이언트를 찾지 못했습니다",
    "Couldn't find host.": "호스트를 찾지 못했습니다", "Link failed.": "링크에 실패했습니다",
    "Starting link.": "링크를 시작합니다", "Connection lost.": "연결이 끊겼습니다",
    "Press A to connect, B to cancel.": "A: 연결, B: 취소",
    "Connection handshake failed.": "연결 확인에 실패했습니다", "Connected to host.": "호스트에 연결했습니다",
    "Connection cancelled.": "연결을 취소했습니다", "Host ROM:": "호스트 ROM:",
    "Filename:": "파일명:", "Link Type:": "링크 종류:", "ROM Title:": "ROM 제목:",
    "Cartridge type:": "카트리지 종류:", "ROM Size:": "ROM 크기:", "RAM Size:": "RAM 크기:",
    "Please restart GameYob.": "GameYob을 다시 시작해 주세요",
    "Error opening border.": "보더 파일을 열 수 없습니다", "Invalid border image.": "올바르지 않은 보더 이미지입니다",
    "Waiting for room...": "방을 기다리는 중…", "Searching for rooms...": "방을 찾는 중…",
    "Room found.": "방을 찾았습니다", "No room found.": "방을 찾지 못했습니다",
    "Network unavailable.": "네트워크를 사용할 수 없습니다", "Disconnected.": "연결을 해제했습니다",
    "Language template could not be created.": "언어 템플릿을 만들 수 없습니다",
    "Local link started.": "로컬 링크를 시작했습니다",
    "GBC BIOS selected. Reset the game to apply it.": "GBC BIOS를 선택했습니다. 게임을 초기화하면 적용됩니다",
    "Invalid GBC BIOS file.": "올바르지 않은 GBC BIOS 파일입니다"
}


def complete(overrides: dict[str, str]) -> dict[str, str]:
    return {key: overrides.get(key, key) for key in dict.fromkeys(ENGLISH_KEYS)}


def write_files(output_dir: Path, code: str, name: str, strings: dict[str, str]) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    payload = {"metadata": {"code": code, "name": name}, "strings": strings}
    (output_dir / f"{code}.json").write_text(
        json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )

    ini = ["[language]", f"code={code}", f"name={name}", "", "[strings]"]
    ini.extend(f"{key}={json.dumps(value, ensure_ascii=False)}" for key, value in strings.items())
    (output_dir / f"{code}.ini").write_text("\n".join(ini) + "\n", encoding="utf-8")

    yaml = ["language:", f"  code: {json.dumps(code)}", f"  name: {json.dumps(name, ensure_ascii=False)}", "strings:"]
    yaml.extend(
        f"  {json.dumps(key)}: {json.dumps(value, ensure_ascii=False)}"
        for key, value in strings.items()
    )
    (output_dir / f"{code}.yaml").write_text("\n".join(yaml) + "\n", encoding="utf-8")

    xml = [f"<language code={quoteattr(code)} name={quoteattr(name)}>", "  <strings>"]
    xml.extend(
        f"    <string key={quoteattr(key)}>{escape(value)}</string>"
        for key, value in strings.items()
    )
    xml.extend(["  </strings>", "</language>"])
    (output_dir / f"{code}.xml").write_text("\n".join(xml) + "\n", encoding="utf-8")


def cpp_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def write_builtin_file(output: Path) -> None:
    lines = [
        "// Generated by tools/generate_language_files.py. Do not edit by hand.",
        "static const char* const kEnglishKeys[] = {",
    ]
    lines.extend(f"    {cpp_string(key)}," for key in dict.fromkeys(ENGLISH_KEYS))
    lines.extend(["};", ""])

    for code, language_entries in (("Ja", JA), ("Ko", KO)):
        lines.append(f"static const BuiltinLanguageEntry kBuiltin{code}[] = {{")
        lines.extend(
            f"    {{{cpp_string(key)}, {cpp_string(value)}}},"
            for key, value in language_entries.items()
        )
        lines.extend(["};", ""])

    lines.extend([
        "static const BuiltinLanguage kBuiltinLanguages[] = {",
        "    {\"ja\", kBuiltinJa, sizeof(kBuiltinJa) / sizeof(kBuiltinJa[0])},",
        "    {\"ko\", kBuiltinKo, sizeof(kBuiltinKo) / sizeof(kBuiltinKo[0])},",
        "};",
        "",
    ])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, default=Path("languages"))
    parser.add_argument(
        "--builtin-output",
        type=Path,
        default=Path("platform/common/builtin_languages.inc"),
    )
    args = parser.parse_args()
    write_files(args.output_dir, "en", "English", complete({}))
    write_files(args.output_dir, "ja", "日本語", complete(JA))
    write_files(args.output_dir, "ko", "한국어", complete(KO))
    write_builtin_file(args.builtin_output)
    print(
        f"generated 12 language files in {args.output_dir} and "
        f"{args.builtin_output}"
    )


if __name__ == "__main__":
    main()
