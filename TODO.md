# GameYob Custom · TODO

Baseline / 기준: [v0.5.17](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.17) · [Release notes / 변경 내역](docs/releases/v0.5.17.md) ·
[Compatibility / 호환성](docs/features/emulation-compatibility.md) · [Guides / 가이드](docs/guides/user-guide.ko.md)

## v0.5.18 proposal / 다음 버전 제안

**Protect settings and cheats first.** Verify the new Local Link exit on the
released DS/DSi build in parallel. This is a proposed scope, not a release.

**권장 순서: S4 설정 저장 보호 → C1 ROM별 치트 분리 → H8 실기 대조.**
H3은 지금 배포된 v0.5.17로 먼저 확인할 수 있다. 구버전 상태 파일(S3)은
사본을 확보한 뒤 검증한다. 실기에서 저장 손실이나 진행 불가가 재현되면 그 수정을 우선한다.

- **선정 이유:** [설정 저장 메뉴](platform/common/menu.cpp)의 최종 안내는 언어 템플릿 생성 결과만 참조한다.
  [설정](platform/common/config.cpp)과 [치트](platform/common/cheats.cpp)는 기존 파일을 쓰기 모드로 열고
  호출자에게 성공 여부를 돌려주지 않는다. 저장에 실패해도 성공으로 표시될 수 있다.
- **치트 경로:** [불러오기](platform/common/gbmanager.cpp)는 원래 이름과 [대체 이름](platform/common/romfile.cpp)을
  확인하지만 저장은 원래 이름으로만 시도한다. ROM을 해제할 때 치트를 초기화하므로,
  같은 제목의 게임 간 치트 혼입은 확인된 결함이 아니라 검증할 가설이다.
- **완료 기준:** 저장 실패·재시도와 ROM 교체 시험을 자동화하고, 새 프로세스에서 파일 내용을 다시 확인한다.
  기존 저장·통신·화면·음향 회귀 시험과 DS·DSi 빌드를 통과한 뒤 실기 결과는 시험한 리비전에만 기록한다.

**Priority / 우선순위:** P1 이번 주기 우선 · P2 후속 확인 · P3 장기 · Hold 근거 또는 재개 결정 대기.

**Difficulty / 난이도:** 하·중·상·최상. 개발은 변경 범위와 회귀 위험, 실기는 장비와 재현 부담 기준이다.

## v0.5.17 baseline / 배포된 범위

[호환성 기록](docs/features/emulation-compatibility.md)의 **시험판 실기 보고**와 정식 ZIP 검증은 구분한다.
H1·H4·H5는 `5ae25969ef52-t`에서 정상 보고를 받았다. **H3의 새 종료 메뉴는 그 이후 추가됐다.**

| ID | 배포·검증 결과 | 남은 확인 |
|---|---|---|
| S1·S2 / H3 | 기존 저장·로컬 링크에 2P만 종료하는 메뉴 추가. [PC 시험](tests/save_transition_test.cpp)에서 조작 전환, 쓰기 실패 후 재시도, 1P 실행 유지 및 저장 분리 확인. | H3 새 메뉴, H1 저장·RTC |
| W1 | [NiFi 패킷](tests/nifi_protocol_test.cpp)·[세션](tests/nifi_ds_session_test.py)에서 케이블·SGB 총 462프레임, 지연·중복·재접속, 119/120회 대기 경계 확인. | H4 기기 조합·장시간 동기화 |
| S3 | [상태 파일](tests/state_validation_test.cpp) v1–8 합성 14건과 오류 25건, 과거 v3·v5·v7 코드로 PC에서 생성한 파일의 v8 전환 확인. | 아래 S3 실기 생성 파일 사본 |
| V1·A1 | [CGB 우선순위](tests/gb_render_rules_test.cpp) 수정. [창 전환](tests/ds_window_transition_test.py)·[좌우 음량과 채널 배정](tests/ds_sound_routing_test.py) 시험 추가. 믹서 변경 없음. | H5 다른 장면·런처 |

## Engineering and investigation / 개발·조사

| ID | 우선 | 난이도 | Work / 작업 | 완료 기준 |
|---|---|---|---|---|
| S4 | P1 | 상 | Settings / 설정·치트 저장 보호 | `gameyobds.ini`와 저장 대상 `.cht` 각각 열기·부분 쓰기·flush·닫기·교체 실패를 시험한다. 실패한 파일은 이전 정상본을 보존하고 오류를 표시한다. 치트가 없을 때는 `.cht` 저장을 건너뛰고 기존 사용자 언어 파일을 덮어쓰지 않는다. |
| C1 | P1 | 중 | Cheats / ROM별 치트 분리 | 내부 제목이 같은 다른 ROM을 A→B→A로 교체한다. 한글 파일명·대체 파일명·치트 없음 조건에서 목록과 활성 상태가 섞이지 않고 Game Genie를 끄면 원래 값이 복원되는지 확인한다. 저장 뒤에도 같은 치트 파일을 다시 읽어야 한다. GameShark `0x8x`는 지정한 SRAM 주소만 변경하고 기존 뱅크로 복귀해야 한다. |
| PR1 | P2 | 중 | Printer / 인쇄 호환성 | [BMP 시험](tests/gbprinter_test.cpp)에 AN6J 외 게임의 연속·독립 인쇄 사례를 추가해 파일 수·행 순서·기존 파일 보존을 확인한다. 복수 매수·실제 여백·노출 효과는 사양 확인 후 별도 구현한다. |
| Q1 | P2 | 중 | Compatibility / 게임별 회귀 기록 | 한 주사선 안에서 창 위치(WX)를 바꾸는 게임과 SGB 호스트 사운드를 쓰는 게임의 재현 장면·기대값을 확보한다. 언어판·실행 모드별로 호환성 기록을 늘리고 미구현 동작을 구분한다. |
| G1 | P3 | 최상 | SGB CPU | 65C816 분기 256/256은 정확도 보장이 아님. 명령 타이밍·외부 IRQ·실제 호스트 프로그램 실행 기록 대조. |
| G2 | P3 | 최상 | SGB audio / 사운드 | SPC700 분기 21/256에서 타이머·I/O 및 명령 범위 확대. DSP 음량 변화·키 온/오프·에코 등 검증. |
| G3 | P3 | 상 | SGB graphics / 그래픽 | 프로토타입 OBJ의 최종 합성·우선순위 구현. 시판 SGB의 OBJ_TRN 무시 정책과 일반 GB/GBC 동작 유지. |
| M1 | P3 | 상 | Rare hardware / 희귀 카트리지 | MBC7 쓰기 대기·센서 타이밍, HuC1 외부 IR 수신, HuC3 MCU·IR·톤 동작을 별도 근거와 시험으로 보완. |
| M2 | Hold | 미정 | Mapper 0x15–0x17 | 신뢰할 수 있는 레지스터 자료나 재현 기록 확보 전에는 미상 유지. 다른 매퍼에 임의 대응하지 않음. |
| N1 | Hold | 최상 | Native 3DSX / 네이티브 3DSX | 성능·확대·LAN·브리지·배포 재개 조건은 [보류 목록](backup/3dsx/TODO.md)에서만 관리. 3DS의 DS 모드는 아래 실기 시험에 포함. |

합성 시험은 실기 전원 차단이나 SD 카드 손상에 대한 보호를 보증하지 않는다. 반드시 저장 사본으로 시험한다.
세부 범위: [SGB host](docs/features/sgb-host-coverage.md) · [Cartridges](docs/features/rare-cartridge-validation.md).

## Fixture needed / 실기 생성 파일 대기

| ID | 우선 | 난이도 | 필요한 자료 | 확인 절차 |
|---|---|---|---|---|
| S3 | P2 | 중 | 구버전에서 실기로 만든 `.ys*` 사본과 생성 버전·기기 정보 | 사본 복원 → v8 새 슬롯 저장 → 앱 재실행 후 진행 위치·SRAM·RTC 비교. 사본을 확보하면 PC에서도 분석할 수 있다. |

초기 v3 시계 필드와 RAM 헤더 `0x04`의 16·4뱅크 구분을 우선 확인한다.
정상적인 짧은 v4와 구별할 수 없는 손상 파일까지 복구를 보장하지 않는다.

## Hardware verification only / 실기 검증만 남은 항목

아래는 v0.5.17에 **이미 구현된 동작**을 확인하는 항목이다. 미확인은 결함 판정이 아니다.
**Debug → Version Info**의 Target·Revision과 런처가 선택한 실제 실행 모드를 함께 기록한다.
H3·H8은 다음 개발과 관련이 깊지만 v0.5.17에서도 기준 결과를 기록할 수 있다.

| ID | 우선 | 난이도 | Check / 항목 | 합격 기준 |
|---|---|---|---|---|
| H3 | P1 | 중 | Local Link / 로컬 링크 종료 | 교환·대전 종료 후 양쪽 게임에서 저장 → 1P와 2P 조작 중 각각 **통신 → 로컬 링크 종료** → 1P가 초기화 없이 계속 진행 → 재시작 후 `.sav`와 `.sa2` 분리 확인. 자동 저장 켬·끔 × 조작 대상 1P·2P의 네 조건을 각각 기록한다. |
| H8 | P1 | 중 | Cheats / GameShark | 같은 저장 사본에서 `0x8x` 코드를 끈 경우와 켠 경우를 비교한다. 지정한 SRAM 뱅크의 대상 주소만 바뀌고 게임이 사용하던 뱅크는 유지돼야 한다. |
| H4 | P2 | 상 | [NiFi / 두 기기](docs/features/wireless-link.md) | DS↔DS, DSi↔DSi, 3DS의 DS 모드↔DS 또는 DSi 조합별로 양쪽 역할을 바꿔 연결·취소·재접속, 실제 교환, 장시간 동기화, 통신 중단 후 메뉴 복귀를 확인한다. 플레이 시간과 최초 불일치 시점을 기록한다. |
| H5 | P2 | 중 | Display & audio / 화면·음향 | 악마성에서 L 가속과 해제를 반복하고 확대·메뉴 복귀·ROM 교체 전후의 가로선·잔상·소리 끊김을 비교한다. 좌우가 구분되는 장면에서 채널 분리도 확인한다. |
| H1 | P2 | 중 | Save & RTC / 저장·시계 | 자동 저장 On/Off 각각 게임 내 저장 → 정상 종료 → 재실행. 상태 슬롯 교체·일시중단 후 복귀, RTC 경과 확인. 별도 시험용 카드에서 안전하게 재현 가능한 쓰기 실패에 한해 메뉴 유지·재시도 후 재읽기 확인. |
| H2 | P2 | 하 | Printer / 테일즈 AN6J | 일반 저장 사본으로 GB Printer On, 링크 Off. 타이틀에서 시험한 캐릭터를 인쇄해 그림 128줄과 글자 16줄이 **160×144 BMP 한 장**에 보이고 재인쇄 시 기존 파일이 유지되는지 확인. 농도 75·100·125%를 일본어판·한글판과 런처별로 기록. |
| H6 | P2 | 상 | Cartridge comparison / 원본 카트리지 대조 | MBC7 EEPROM·기울기 방향, HuC1 ROM/RAM 뱅킹, HuC3 기본 RTC·저장을 실제 카트리지 동작과 비교. 미구현 IR·톤·정밀 타이밍은 M1로 분리. |
| H7 | P2 | 중 | Peripherals / 주변기기 | DS·DS Lite에서 [Slot-2 럼블](docs/releases/v0.5.13.md) 감지와 강도, DSi 모드에서 Slot-2 비접근 확인. 카메라 지원 DSi에서 내·외부 전환 및 종료 후 재진입 확인. |

**이전 시험판:** `264104070e45-t`에서 H1과 기존 H3 동작을 확인했다. 새 종료 메뉴는 포함되지 않았다.
H2는 `571b51d0b445-t` 실기에서 100 → 125 → 75 → 100%로 인쇄한 BMP 4장을 확인했다. 두 언어판의 75–125% 전 구간은 PC 코어 결과다.

**안전:** 세이브·상태·인쇄물은 사본으로만 시험한다. 저장 중 전원을 끄거나 SD 카드를 뽑지 않는다.
연결 상대의 SRAM을 받는 시험은 양쪽을 먼저 백업한다.

## Evidence and updates / 기록과 갱신

- **확인된 범위:** [v0.5.15](docs/releases/v0.5.15.md) 개발 중 한국어판 포켓몬스터 은의 Detect GBA 부팅은 제보자가 실기에서 확인했다. 테일즈 인쇄 결합은 두 판 모두 PC 코어에서 확인했다. 한글패치판 인쇄 메뉴 글자 문제는 GameYob 작업에서 제외한다.
- [악마성 배속 가로선 #8](https://github.com/GimoXagros/GameYob/issues/8)은 FF8A에서 제보자가 해결을 확인했다. 새 재현 근거가 없다면 회귀 시험으로만 유지한다.
- **갱신 규칙:** 새 항목은 고유 ID를 부여한다. 일부 기종 통과는 해당 조합만 기록한다. 실패하면 [이슈](https://github.com/GimoXagros/GameYob/issues/new)에 재현 절차를 남기고 ID로 연결한다. 완료하면 근거를 [호환성 기록](docs/features/emulation-compatibility.md) 또는 릴리스 노트에 옮기고 목록에서 내린다.
- **기록 양식:** `ID | 날짜 | 버전·리비전 | 기기·런처·실행 모드 | ROM SHA-256 | 설정·절차 | 기대값 → 실제값 | PASS/FAIL/BLOCKED | 이슈·근거`. ROM, BIOS, 개인 세이브와 인쇄물은 올리지 않는다.
