# Pintos Project 2 — Threads

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/threads)

## 개요

[Project 1](../Project1/README.md)의 제출 코드(`f984020`)에서 타이머와 스케줄러를 수정했다. 기본 모드에서는 잠금 대기 관계를 반영해 우선순위를 정하고, `-mlfqs` 모드에서는 CPU 사용량과 `nice` 값에 따라 우선순위를 계산한다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| Alarm Clock | 깨어날 틱을 기준으로 대기 목록을 정렬한다. 대기 중인 스레드는 차단하고, 타이머 인터럽트에서 기한이 된 스레드를 깨운다. | [timer.c](src/devices/timer.c) |
| 우선순위 스케줄링 | 유효 우선순위가 가장 높은 스레드를 선택한다. 동률이면 준비된 순서를 따르고 더 높은 우선순위의 스레드가 준비되면 선점한다. | [thread.c](src/threads/thread.c) |
| Priority Donation | 잠금 대기 관계를 따라 우선순위를 전달한다. 잠금을 해제할 때는 남아 있는 기부 관계로 유효 우선순위를 다시 계산한다. | [synch.c](src/threads/synch.c), [thread.c](src/threads/thread.c) |
| Priority Aging | `-aging`에서는 준비 상태로 대기한 틱마다 보너스를 1씩 더한다. 유효 우선순위는 최대 63이며 실행을 시작하면 보너스를 초기화한다. | [thread.c](src/threads/thread.c) |
| BSD MLFQS | `nice`, `recent_cpu`, `load_avg`를 이용해 우선순위를 계산한다. 부호 있는 17.14 고정소수점을 사용하고 곱셈과 나눗셈의 중간값은 64비트로 처리한다. | [fixed-point.h](src/threads/fixed-point.h) |

`-aging`과 `-mlfqs`를 함께 지정하면 옵션 순서와 관계없이 MLFQS가 적용된다. 이때는 우선순위를 직접 지정할 수 없고, 우선순위 기부와 Aging 보너스도 적용되지 않는다.

## 문제 해결

### 같은 틱에 깨어난 스레드의 실행 순서

`timer_sleep()`의 반복 대기를 없앤 뒤 Alarm Clock 테스트 6개 중 `alarm-priority`만 실패했다. 같은 틱에 깨어난 스레드는 모두 준비 상태가 되지만, 실제 실행 순서는 준비 큐에서 다음 스레드를 고를 때 결정된다. 이때 유효 우선순위를 비교하고, 타이머 인터럽트 도중 선점이 필요하면 인터럽트에서 복귀할 때 스레드를 전환하도록 했다.

### MLFQS 갱신 순서

초기에는 MLFQS 테스트 9개 중 2개만 통과했다. 고정소수점 연산의 반올림 조건을 점검하고 [`mlfqs_tick()`](src/threads/thread.c)에서 갱신 주기가 겹칠 때 다음 순서를 지키도록 했다.

1. 매 틱 실행 중인 스레드가 유휴 스레드가 아니면 `recent_cpu`를 1 늘린다.
2. 매초 `load_avg`를 먼저 계산한 뒤, 이 값으로 유휴 스레드를 제외한 각 스레드의 `recent_cpu`를 갱신한다.
3. 4틱마다 갱신된 값을 사용해 우선순위를 다시 계산한다.

## 검증 결과

로컬 Ubuntu 22.04 WSL2, GCC 11.4.0, QEMU 6.2.0 환경에서 [공식 Threads 테스트](src/tests/threads) **29개 중 29개**를 통과했다.

| 테스트 | 초기 | 최종 |
| --- | ---: | ---: |
| Alarm Clock | 5/6 | 6/6 |
| MLFQS | 2/9 | 9/9 |

공식 테스트 외에 `priority-lifo`로 스레드 16개의 실행 순서를 확인했다.

## 빌드 및 테스트

[개발 환경](../README.md#빌드-및-테스트)을 갖춘 뒤 저장소 루트에서 실행한다.

```bash
export PATH="$PWD/Project2/src/utils:$PATH"
make -C Project2/src/threads
make -C Project2/src/threads -j1 check
```

개별 결과는 `Project2/src/threads/build/results`에서 확인한다.

MLFQS 테스트는 [Make.tests](src/tests/threads/Make.tests)에 지정된 480초 제한을 유지하고 순차 실행한다. `Project2/Makefile`의 `check` 대상은 존재하지 않는 `Project2/tests`를 참조하므로 위 명령처럼 `src/threads`에서 실행한다.

사용자 프로그램 회귀 테스트는 저장소 루트에서 다음과 같이 실행한다.

```bash
export PATH="$PWD/Project2/src/utils:$PATH"
make -C Project2/src/examples
make -C Project2/src/userprog
make -C Project2/src/userprog -j4 check
```
