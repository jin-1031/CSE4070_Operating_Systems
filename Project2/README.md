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
| Project #2 공식 테스트 | 64개 파일 적용·보존 |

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

```sh
export PATH="$PWD/Project2/src/utils:$PATH"
cd Project2/src/userprog
make
make -j4 check
```
