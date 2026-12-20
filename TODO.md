# GameYob Custom · TODO

Baseline / 기준: [v0.5.15](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.15)
([ff777e41e6c8](https://github.com/GimoXagros/GameYob/commit/ff777e41e6c8f55b454d06c66390657d01c5ba97)) ·
[Compatibility / 호환성](docs/features/emulation-compatibility.md) · [Guides / 가이드](docs/guides/user-guide.ko.md)

## Proposed v0.5.16 / 다음 버전 제안

**Protect saves first, then verify printing and Local Link on DS/DSi.**
This is a proposal, not a release commitment. Hardware rows require evidence,
not a new implementation. A failed check should open a separate reproducible bug.

1. **저장 보호(S1·S2):** 저장할 수 없는 상태를 알리고, 저장 실패 후에 설정 변경이나
   연결이 그대로 진행되지 않게 한다. 실패를 주입한 자동 시험과 새 프로세스에서의 재읽기를 먼저 통과시킨다.
2. **실기 확인(H1–H3):** v0.5.15를 대조군으로 저장·인쇄·로컬 링크를 시험한다.
   v0.5.16 후보에서는 변경한 경로를 다시 시험한다. 두 버전의 결과를 섞지 않는다.
3. **출시 판단:** [빌드·회귀 검사](BUILDING.md) 통과, 새 저장 손실이나 재현 가능한
   진행 불가 문제 없음, 기종별 시험 결과와 미시험 범위 공개를 권장한다. SGB 전체 구현은 별도 과제로 둔다.

**Priority / 우선순위:** P1 다음 버전 권장 · P2 후속 호환성 · P3 장기 · Hold 근거 또는 재개 결정 대기.
**Difficulty / 난이도:** 하·중·상·최상. 개발은 변경 범위와 회귀 위험, 실기는 장비와 재현 부담 기준이다.

## Engineering and investigation / 개발·조사

| ID | 우선 | 난이도 | Work / 작업 | 완료 기준 |
|---|---|---|---|---|
| S1 | P1 | 중 | Save unavailable / 세이브 열기 실패 안내 | [ROM 로드](platform/common/gbmanager.cpp) 중 저장 불가 시 로그 외에 사용자가 알아볼 경고와 재시도 경로 제공. 저장이 필요 없는 ROM과 구분하고 기존 파일 보존 확인. |
| S2 | P1 | 상 | Failed sync / 저장 실패 후 전환 보호 | [자동 저장 전환](platform/common/menu.cpp), [SGB 무선 참가](platform/ds/arm9/source/nifi.cpp), [ROM 해제](platform/common/gameboy.cpp)에서 동기화 반환값 점검. 실패 시 로컬 RAM을 교체·해제하지 않고 재시도 후 양쪽 저장·RTC 재확인. |
| S3 | P2 | 중 | Legacy states / 구버전 상태 파일 | 실제 확보한 버전별 사본으로 열기·재저장·재부팅 확인. 합성 v1–8 시험과 분리해 미확보 버전 표시. 원본은 공개하지 않음. |
| V1 | P2 | 상 | Video / 화면 회귀 | 스캔라인 도중 WX 변경, 배경·창·스프라이트 우선순위를 재현하는 장면과 기대 결과 추가. 기존 FF8A 배속 수정 유지 확인. |
| PR1 | P2 | 중 | Printer / 인쇄 호환성 | [현행 BMP 시험](tests/gbprinter_test.cpp)에 다른 게임의 연속·독립 인쇄 경계 사례 추가. 복수 매수, 실제 여백·노출 효과는 별도 사양 확인 후 구현. |
| C1 | P3 | 중 | Cheats / 치트 식별 | [cheatsRomTitle](platform/common/cheats.cpp) 의존 정리 전 동일 내부 제목·다른 파일의 교체 시험 추가. 치트 상태 혼입 여부 확인. |
| G1 | P3 | 최상 | SGB CPU | 65C816 분기 256/256은 정확도 보장이 아님. 명령 타이밍·외부 IRQ·실제 호스트 프로그램 실행 기록 대조. |
| G2 | P3 | 최상 | SGB audio / 사운드 | SPC700 분기 21/256에서 타이머·I/O 및 명령 범위 확대. DSP 음량 변화·키 온/오프·에코 등 검증. |
| G3 | P3 | 상 | SGB graphics / 그래픽 | 프로토타입 OBJ의 최종 합성·우선순위 구현. 시판 SGB의 OBJ_TRN 무시 정책과 일반 GB/GBC 동작 유지. |
| M1 | P3 | 상 | Rare hardware / 희귀 카트리지 | MBC7 쓰기 대기·센서 타이밍, HuC1 외부 IR 수신, HuC3 MCU·IR·톤 동작을 별도 근거와 시험으로 보완. |
| M2 | Hold | 미정 | Mapper 0x15–0x17 | 신뢰할 수 있는 레지스터 자료나 재현 기록 확보 전에는 미상 유지. 다른 매퍼에 임의 대응하지 않음. |
| N1 | Hold | 최상 | Native 3DSX / 네이티브 3DSX | 성능·확대·LAN·브리지·배포 재개 조건은 [보류 목록](backup/3dsx/TODO.md)에서만 관리. 3DS의 DS 모드는 아래 실기 시험에 포함. |

S1·S2는 코드 검토에서 찾은 위험 경로이며 실기 데이터 손실이 확인됐다는 뜻은 아니다.
세부 범위: [SGB host](docs/features/sgb-host-coverage.md) · [Cartridges](docs/features/rare-cartridge-validation.md).

## Hardware verification only / 실기 검증만 남은 항목

아래는 **현재 구현된 범위**의 시험이다. 결과가 나오기 전까지 결함으로 분류하지 않는다.
H1–H3는 가능한 한 DS 모드와 DSi 모드에서 각각 기록한다. **Debug → Version Info → Target**에서 실제 실행 모드를 확인한다.

| ID | 우선 | 난이도 | Check / 항목 | 합격 기준 |
|---|---|---|---|---|
| H1 | P1 | 중 | Save & RTC / 저장·시계 | 자동 저장 On/Off 각각 게임 내 저장 → 정상 종료 → 재실행. 상태 슬롯 교체·일시중단 후 복귀, RTC 경과 확인. 별도 시험용 카드에서 안전하게 재현 가능한 쓰기 실패에 한해 메뉴 유지·재시도 후 재읽기 확인. |
| H2 | P1 | 하 | Printer / 테일즈 AN6J | 일반 저장 사본으로 GB Printer On, 링크 Off. 타이틀에서 시험한 캐릭터를 인쇄해 그림 128줄과 글자 16줄이 **160×144 BMP 한 장**에 보이고 재인쇄 시 기존 파일이 유지되는지 확인. 일본어판·한글판 각각 기록. |
| H3 | P1 | 중 | Local Link / 한 기기 | 같은 ROM으로 두 인스턴스 시작 → Swap Focus → 교환 또는 대전 → 종료·재실행. 1P .sav와 2P .sa2가 섞이지 않고 진행 상황이 각각 유지되는지 확인. |
| H4 | P2 | 상 | [NiFi / 두 기기](docs/features/wireless-link.md) | DS↔DS, DSi↔DSi, 3DS의 DS 모드↔DS 또는 DSi를 구분. 호스트·클라이언트 연결, 취소·재연결, 실제 교환, 장시간 동기화 및 통신 중단 후 메뉴 복귀 확인. |
| H5 | P2 | 중 | Display & audio / 화면·음향 | 같은 장면에서 확대·배속·메뉴 복귀·ROM 교체 후 잔상·가로선·소리 끊김 여부와 좌우 채널을 비교. |
| H6 | P2 | 상 | Cartridge comparison / 원 카트리지 대조 | MBC7 EEPROM·기울기 방향, HuC1 ROM/RAM 뱅킹, HuC3 기본 RTC·저장을 실제 카트리지 동작과 비교. 미구현 IR·톤·정밀 타이밍은 M1로 분리. |
| H7 | P2 | 중 | Peripherals / 주변기기 | DS·DS Lite에서 [Slot-2 럼블](docs/releases/v0.5.13.md) 감지와 강도, DSi 모드에서 Slot-2 비접근 확인. 카메라 지원 DSi에서 내·외부 전환 및 종료 후 재진입 확인. |
| H8 | P2 | 중 | Cheats / GameShark | 별도 저장 사본에서 0x8x 코드 적용 전후를 비교해 지정한 외부 SRAM 뱅크의 대상 주소만 바뀌는지 확인. |

**안전:** 세이브·상태·인쇄물은 사본으로만 시험한다. 저장 중 전원을 끄거나 SD 카드를 뽑지 않는다.
연결 상대의 SRAM을 받는 시험은 양쪽을 먼저 백업한다.

## Evidence and updates / 기록과 갱신

- **확인된 범위:** [v0.5.15](docs/releases/v0.5.15.md) 개발 중 한국어판 포켓몬스터 은의 Detect GBA 부팅은 제보자가 실기에서 확인했다. 테일즈 인쇄 결합은 두 판 모두 PC 코어에서 확인했다. 한글패치판 인쇄 메뉴 글자 문제는 GameYob 작업에서 제외한다.
- [악마성 배속 가로선 #8](https://github.com/GimoXagros/GameYob/issues/8)은 FF8A에서 제보자가 해결을 확인했다. 새 재현 근거가 없다면 회귀 시험으로만 유지한다.
- **갱신 규칙:** 새 항목은 고유 ID를 부여한다. 일부 기종 통과는 해당 조합만 기록한다. 실패하면 [이슈](https://github.com/GimoXagros/GameYob/issues/new)에 재현 절차를 남기고 ID로 연결한다. 완료하면 근거를 [호환성 기록](docs/features/emulation-compatibility.md) 또는 릴리스 노트에 옮기고 목록에서 내린다.
- **기록 양식:** `ID | 날짜 | 버전·리비전 | 기기·런처·실행 모드 | ROM SHA-256 | 설정·절차 | 기대값 → 실제값 | PASS/FAIL/BLOCKED | 이슈·근거`. ROM, BIOS, 개인 세이브와 인쇄물은 올리지 않는다.
