# GameYob Custom · TODO

Baseline / 기준: [v0.5.16](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.16) · [Release notes / 변경 내역](docs/releases/v0.5.16.md) ·
[Compatibility / 호환성](docs/features/emulation-compatibility.md) · [Guides / 가이드](docs/guides/user-guide.ko.md)

## v0.5.16 results / 완료 및 후속 확인

S1 and S2 shipped. Users reported successful save/RTC, character printing
and Local Link tests on development builds. The checks below cover remaining
device combinations and failure cases, not three unresolved defects.

- **S1·S2 완료:** [저장 전환 시험](tests/save_transition_test.cpp)에서 실패 후 재시도,
  상태 복원 및 새 프로세스의 1P·2P SRAM/RTC 재읽기를 확인했다.
- **H1·H2·H3 실기 정상 보고:** [호환성 기록](docs/features/emulation-compatibility.md)에
  시험 빌드와 검증 범위를 기록했다. 두 기기 간 무선 링크(H4)는 로컬 링크와 별도다.

## v0.5.17 proposal / 다음 버전 제안

Prioritize two-device NiFi recovery and legacy save-state compatibility.
Compare video and audio with v0.5.16 before changing the renderer or mixer.
This is a plan, not a list of confirmed bugs or shipped fixes.

| 순서 | 범위 | 목표와 판단 기준 |
|---|---|---|
| 1 | W1 + H4 · 무선 링크 | PC에서 유실·지연을 반복 재현하고, 두 기기에서 연결 → 교환 → 연결 종료 → 재접속을 확인한다. PC 통과로 무선 실기 결과를 대신하지 않는다. |
| 2 | S3 · 이전 버전 호환성 | 구버전 상태 사본을 확보한 형식부터 복원·재저장한다. 실제 파일이 없는 버전은 미검증으로 남긴다. |
| 3 | H5 · 화면·음향 비교 | 같은 기기·설정·장면에서 v0.5.16과 후보 빌드를 비교한다. 차이가 있으면 V1·A1의 해당 사례부터 자동화하고 수정한다. |

**후보 검수:** [기존 회귀 시험과 DS·DSi 빌드 검사](BUILDING.md)를 통과하고, 변경한 경로의 재현 사례를 다시 확인한다.
저장 손실·멈춤이 재현되면 배포를 보류한다. 장비·자료가 없는 조합은 `BLOCKED`로 기록하고 통과 범위에서 제외한다.
저장·링크 전환 코드를 변경하면 H1·H3을 우선 재확인한다.

**Priority / 우선순위:** P1 다음 버전 권장 · P2 후속 호환성 · P3 장기 · Hold 근거 또는 재개 결정 대기.
**Difficulty / 난이도:** 하·중·상·최상. 개발은 변경 범위와 회귀 위험, 실기는 장비와 재현 부담 기준이다.

## Engineering and investigation / 개발·조사

| ID | 우선 | 난이도 | Work / 작업 | 완료 기준 |
|---|---|---|---|---|
| W1 | P1 | 상 | NiFi / 무선 복구 회귀 시험 | [패킷](tests/nifi_protocol_test.cpp)·[세션](tests/nifi_ds_session_test.py) 시험을 확장한다. 입력 유실 후 재전송, 지연·중복 입력이 64프레임 버퍼를 한 바퀴 돈 후 도착하는 경우, 연결 취소 후 재접속을 반복한다. 정상 입력 순서 복구와 이전 세션 입력 혼입 방지를 확인한다. |
| S3 | P1 | 중 | Legacy states / 구버전 상태 파일 | [합성 v1–8](tests/state_validation_test.cpp)과 실제 `.ys*` 사본을 구분한다. 확보한 형식별로 복원 → 새 슬롯에 현행 v8로 저장 → 새 프로세스에서 불러와 진행 상태 비교. 원본은 변경·공개하지 않는다. |
| V1 | P2 | 상 | Video / 화면 회귀 | [기존 렌더링 규칙 시험](tests/gb_render_rules_test.cpp)에 스캔라인 도중 WX 변경, 배경·창·스프라이트 우선순위를 재현하는 장면과 기대 결과 추가. FF8A 배속 수정은 H5로 재확인. |
| A1 | P2 | 중 | DS audio / 좌우 음량 회귀 | [DS 음향 처리](platform/ds/arm7/source/sound.c)의 NR50 좌우 음량 차이와 NR51 채널 배정 변경을 조합해 좌측만·우측만·양쪽·양쪽 해제 시 기대 출력을 시험한다. 실제 청취는 H5로 분리. |
| PR1 | P2 | 중 | Printer / 인쇄 호환성 | [현행 BMP 시험](tests/gbprinter_test.cpp)에 다른 게임의 연속·독립 인쇄 경계 사례 추가. 복수 매수, 실제 여백·노출 효과는 별도 사양 확인 후 구현. |
| C1 | P3 | 중 | Cheats / 치트 식별 | [cheatsRomTitle](platform/common/cheats.cpp) 의존 정리 전 동일 내부 제목·다른 파일의 교체 시험 추가. 치트 상태 혼입 여부 확인. |
| G1 | P3 | 최상 | SGB CPU | 65C816 분기 256/256은 정확도 보장이 아님. 명령 타이밍·외부 IRQ·실제 호스트 프로그램 실행 기록 대조. |
| G2 | P3 | 최상 | SGB audio / 사운드 | SPC700 분기 21/256에서 타이머·I/O 및 명령 범위 확대. DSP 음량 변화·키 온/오프·에코 등 검증. |
| G3 | P3 | 상 | SGB graphics / 그래픽 | 프로토타입 OBJ의 최종 합성·우선순위 구현. 시판 SGB의 OBJ_TRN 무시 정책과 일반 GB/GBC 동작 유지. |
| M1 | P3 | 상 | Rare hardware / 희귀 카트리지 | MBC7 쓰기 대기·센서 타이밍, HuC1 외부 IR 수신, HuC3 MCU·IR·톤 동작을 별도 근거와 시험으로 보완. |
| M2 | Hold | 미정 | Mapper 0x15–0x17 | 신뢰할 수 있는 레지스터 자료나 재현 기록 확보 전에는 미상 유지. 다른 매퍼에 임의 대응하지 않음. |
| N1 | Hold | 최상 | Native 3DSX / 네이티브 3DSX | 성능·확대·LAN·브리지·배포 재개 조건은 [보류 목록](backup/3dsx/TODO.md)에서만 관리. 3DS의 DS 모드는 아래 실기 시험에 포함. |

합성 시험은 실기 전원 차단이나 SD 카드 손상에 대한 보호를 보증하지 않는다. 반드시 저장 사본으로 시험한다.
세부 범위: [SGB host](docs/features/sgb-host-coverage.md) · [Cartridges](docs/features/rare-cartridge-validation.md).

## Hardware verification only / 실기 검증만 남은 항목

아래는 **현재 구현된 범위**의 시험이다. 결과가 나오기 전까지 결함으로 분류하지 않는다.
파일명보다 런처가 정한 실제 실행 모드가 중요하다. **Debug → Version Info**에서 Target과 Revision을 기록한다.
H1–H3은 개발 빌드에서 정상 보고된 항목으로, 정식 ZIP과 아직 시험하지 않은 기기·런처 조합만 보완한다. H1의 실패 시험은 별도 시험용 카드에서만 진행한다.

| ID | 우선 | 난이도 | Check / 항목 | 합격 기준 |
|---|---|---|---|---|
| H4 | P1 | 상 | [NiFi / 두 기기](docs/features/wireless-link.md) | DS↔DS, DSi↔DSi, 3DS의 DS 모드↔DS 또는 DSi 조합별로 양쪽 역할을 바꿔 연결·취소·재접속, 실제 교환, 장시간 동기화, 통신 중단 후 메뉴 복귀를 확인한다. 플레이 시간과 최초 불일치 시점을 기록한다. |
| H5 | P1 | 중 | Display & audio / 화면·음향 | 악마성에서 L 가속과 해제를 반복하고 확대·메뉴 복귀·ROM 교체 전후의 가로선·잔상·소리 끊김을 비교한다. 좌우가 구분되는 장면에서 채널 분리도 확인한다. |
| H1 | P2 | 중 | Save & RTC / 저장·시계 | 자동 저장 On/Off 각각 게임 내 저장 → 정상 종료 → 재실행. 상태 슬롯 교체·일시중단 후 복귀, RTC 경과 확인. 별도 시험용 카드에서 안전하게 재현 가능한 쓰기 실패에 한해 메뉴 유지·재시도 후 재읽기 확인. |
| H2 | P2 | 하 | Printer / 테일즈 AN6J | 일반 저장 사본으로 GB Printer On, 링크 Off. 타이틀에서 시험한 캐릭터를 인쇄해 그림 128줄과 글자 16줄이 **160×144 BMP 한 장**에 보이고 재인쇄 시 기존 파일이 유지되는지 확인. 농도 75·100·125%를 일본어판·한글판과 런처별로 기록. |
| H3 | P2 | 중 | Local Link / 한 기기 | 같은 ROM으로 두 인스턴스 시작 → Swap Focus → 교환 또는 대전 → 종료·재실행. 1P .sav와 2P .sa2가 섞이지 않고 진행 상황이 각각 유지되는지 확인. |
| H6 | P2 | 상 | Cartridge comparison / 원 카트리지 대조 | MBC7 EEPROM·기울기 방향, HuC1 ROM/RAM 뱅킹, HuC3 기본 RTC·저장을 실제 카트리지 동작과 비교. 미구현 IR·톤·정밀 타이밍은 M1로 분리. |
| H7 | P2 | 중 | Peripherals / 주변기기 | DS·DS Lite에서 [Slot-2 럼블](docs/releases/v0.5.13.md) 감지와 강도, DSi 모드에서 Slot-2 비접근 확인. 카메라 지원 DSi에서 내·외부 전환 및 종료 후 재진입 확인. |
| H8 | P2 | 중 | Cheats / GameShark | 별도 저장 사본에서 0x8x 코드 적용 전후를 비교해 지정한 외부 SRAM 뱅크의 대상 주소만 바뀌는지 확인. |

**H2 기준 기록:** 개발 빌드 실기에서 100 → 125 → 75 → 100%로 인쇄한 BMP 4장을 확인했다. 두 언어판의 75–125% 전 구간은 PC 코어 결과다.

**안전:** 세이브·상태·인쇄물은 사본으로만 시험한다. 저장 중 전원을 끄거나 SD 카드를 뽑지 않는다.
연결 상대의 SRAM을 받는 시험은 양쪽을 먼저 백업한다.

## Evidence and updates / 기록과 갱신

- **확인된 범위:** [v0.5.15](docs/releases/v0.5.15.md) 개발 중 한국어판 포켓몬스터 은의 Detect GBA 부팅은 제보자가 실기에서 확인했다. 테일즈 인쇄 결합은 두 판 모두 PC 코어에서 확인했다. 한글패치판 인쇄 메뉴 글자 문제는 GameYob 작업에서 제외한다.
- [악마성 배속 가로선 #8](https://github.com/GimoXagros/GameYob/issues/8)은 FF8A에서 제보자가 해결을 확인했다. 새 재현 근거가 없다면 회귀 시험으로만 유지한다.
- **갱신 규칙:** 새 항목은 고유 ID를 부여한다. 일부 기종 통과는 해당 조합만 기록한다. 실패하면 [이슈](https://github.com/GimoXagros/GameYob/issues/new)에 재현 절차를 남기고 ID로 연결한다. 완료하면 근거를 [호환성 기록](docs/features/emulation-compatibility.md) 또는 릴리스 노트에 옮기고 목록에서 내린다.
- **기록 양식:** `ID | 날짜 | 버전·리비전 | 기기·런처·실행 모드 | ROM SHA-256 | 설정·절차 | 기대값 → 실제값 | PASS/FAIL/BLOCKED | 이슈·근거`. ROM, BIOS, 개인 세이브와 인쇄물은 올리지 않는다.
