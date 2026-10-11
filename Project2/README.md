# Pintos Project #2

## 기반 코드와 작업 범위

Project #1의 User Program 최종 제출 코드(`f984020`)를 기반으로 Alarm Clock, Priority Scheduling, Priority Donation, Priority Aging, BSD/MLFQS를 구현했습니다.

기존 Argument Passing, User Address 검증, File Descriptor 관리, System Call, 부모·자식 Process 동기화 및 추가 System Call 구현은 소스에 유지되어 있습니다. Project #2 구현 과정에서 User Program과 File System 구현은 변경하지 않았습니다.

## 현재 구현 상태

| 항목 | 상태 |
|---|---|
| Alarm Clock | Wake-up Tick으로 정렬한 Sleep List와 원자적인 Block/Wake-up |
| Priority Scheduling | 최고 유효 Priority 선택, 동률 FIFO, 안전한 선점 |
| Priority Donation | Lock 대기 관계로 다중·중첩 전달 및 해제 후 복원 |
| Priority Aging | `-aging`에서 READY 대기 Tick당 보너스 1 증가, 유효 Priority 상한 63, RUNNING 전환 후 보너스 초기화 |
| BSD/MLFQS | `-mlfqs`에서 Nice·Recent CPU·Load Average 계산, 매초 CPU 감쇠와 매 4 Tick Priority 갱신 |
| Fixed-point Arithmetic | Signed 17.14, 부호별 반올림, 64비트 곱셈·나눗셈 중간 연산 |
| Project #2 공식 테스트 | 교수자 압축파일의 64개 파일 적용·보존 |

Aging의 증가율과 실행 후 초기화는 명세의 기아 방지 목적을 충족하기 위한 구현 선택입니다. MLFQS에서는 직접 Priority 설정, Donation, Aging 보너스를 적용하지 않습니다. `-aging`과 `-mlfqs`가 함께 주어지면 옵션 순서와 관계없이 MLFQS 정책을 사용합니다.

## 소스와 Build/Test 경로

Pintos 소스는 `src/`에 있으며 내부 디렉터리와 Makefile 이름을 유지합니다.

- Thread 기능 개발 및 테스트: `Project2/src/threads`
- User Program 회귀 확인: `Project2/src/userprog`
- Pintos 실행 도구: `Project2/src/utils`
- 공식 Thread 테스트: `Project2/src/tests/threads`

Build는 해당 `src/threads` 또는 `src/userprog` 디렉터리의 Makefile을 진입점으로 사용합니다. 상위 `Project2/Makefile`의 기존 `check` 대상은 현재 없는 `Project2/tests`를 참조하므로 테스트 진입점으로 사용하지 않습니다.

로컬 실행 환경은 Ubuntu 22.04 WSL2, GCC 11.4.0, QEMU 6.2.0의 `qemu-system-i386`입니다. 32비트 컴파일·링크 환경과 Pintos 도구가 필요합니다. Repository 루트에서 다음과 같이 실행합니다.

```sh
export PATH="$PWD/Project2/src/utils:$PATH"
cd Project2/src/threads
make
make -j1 check
```

MLFQS 자동 테스트는 공식 `Make.tests`의 480초 제한을 유지하고 순차 실행합니다. `TIMEOUT=120`으로 제한을 단축하지 않습니다.

User Program 회귀는 Repository 루트에서 별도로 실행합니다.

```sh
export PATH="$PWD/Project2/src/utils:$PATH"
cd Project2/src/userprog
make
make -j4 check
```

교수자 평가 항목 `priority-lifo`는 소스·실행 레지스트리에 있지만 자동 `make check` 대상과 `.ck`가 없습니다. Thread 커널의 `Project2/src/threads/build`에서 `pintos -v -- -q run priority-lifo`로 수동 실행합니다. 수동 출력 확인은 자동 PASS 수에 포함하지 않습니다.

## 검증 상태와 원본 보존

최종 구현을 반영한 로컬 커널에서 Thread 자동 테스트 29/29 PASS(MLFQS 9개 포함), 기본 Priority 모드의 User Program 회귀 테스트 80/80 PASS를 확인했습니다. 기존 생성 결과를 제거한 뒤 검사했으며, Project #1의 과거 결과를 재사용한 기록이 아닙니다.

학교 서버와 교수자 채점 환경은 미검증입니다. 제출용 압축파일을 풀어 수행하는 검증도 아직 진행하지 않았습니다.

Project #1 원본 소스, README 및 보고서는 `main` 브랜치와 기준 커밋 `f984020`에서 확인할 수 있습니다. 기존 보고서는 Project #2 작업 트리에서 제외했습니다.

## 제출 준비

`os_prj2_[ID].tar.gz` 내부에는 `[ID]/src/`와 `[ID]/[ID].docx`만 둡니다. 제출 소스는 현재 작업 트리의 `Project2/src`이며, 신규 `threads/fixed-point.h`와 공식 테스트 파일도 포함해야 합니다.

보고서는 교수자가 e-class에 제공한 DOCX 양식을 사용해야 합니다. 양식을 확보하기 전 임의의 최종 보고서를 작성하지 않습니다. 모든 `build/`, 생성 바이너리·디스크·로그·테스트 결과, Git 정보와 임시 파일은 제출에서 제외합니다. `.gitignore`는 일반 압축 명령에 자동 적용되지 않습니다.
