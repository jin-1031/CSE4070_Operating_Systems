# Pintos Project 2 — Threads

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/threads)

## 개요

[Project 1](../Project1/README.md)의 제출 코드(`f984020`)를 기반으로 스레드의 대기와 실행 순서를 제어하는 스케줄러를 구현했다. 사용자 프로그램과 파일 시스템 구현은 유지했다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| Alarm Clock | 깨어날 틱을 기준으로 대기 목록을 정렬한다. 대기 중인 스레드는 차단하고, 타이머 인터럽트에서 기한이 된 스레드를 깨운다. | [timer.c](src/devices/timer.c) |
| 우선순위 스케줄링 | 유효 우선순위가 가장 높은 스레드를 선택한다. 동률이면 준비된 순서를 따르고 더 높은 우선순위의 스레드가 준비되면 선점한다. | [thread.c](src/threads/thread.c) |
| Priority Donation | 잠금 대기 관계를 따라 우선순위를 전달한다. 잠금을 해제할 때는 남아 있는 기부 관계로 유효 우선순위를 다시 계산한다. | [synch.c](src/threads/synch.c), [thread.c](src/threads/thread.c) |
| Priority Aging | `-aging`에서는 준비 상태로 대기한 틱마다 보너스를 1씩 더한다. 유효 우선순위는 최대 63이며 실행을 시작하면 보너스를 초기화한다. | [thread.c](src/threads/thread.c) |
| BSD MLFQS | `nice`, `recent_cpu`, `load_avg`를 이용해 우선순위를 계산한다. 부호 있는 17.14 고정소수점과 곱셈 및 나눗셈의 64비트 중간값을 사용한다. | [fixed-point.h](src/threads/fixed-point.h) |

Aging의 증가율과 초기화 시점은 기아 방지를 위해 선택한 정책이다. `-mlfqs`에서는 수동 우선순위 설정, 기부, Aging 보너스를 사용하지 않는다. 두 옵션을 함께 주면 순서와 관계없이 MLFQS가 적용된다.

## 문제 해결

### 같은 틱에 깨어난 스레드의 실행 순서

반복 대기를 제거한 뒤에도 `alarm-priority`가 실패했다. 타이머가 여러 스레드를 깨운 직후 준비 큐에서 다음 실행 대상을 선택하는 과정까지 추적했다. 준비된 스레드의 유효 우선순위를 비교하고, 인터럽트 처리 중에는 복귀 시점에 실행을 전환하도록 했다.

### MLFQS의 계산 순서

매 틱마다 실행 중인 일반 스레드의 `recent_cpu`를 증가시킨다. 매초 `load_avg`와 전체 일반 스레드의 `recent_cpu`를 순서대로 갱신하고, 4틱마다 우선순위를 다시 계산한다. 갱신 주기가 겹치는 경우의 연산 순서와 고정소수점 반올림 조건을 함께 검토했다.

## 검증 결과

로컬 Ubuntu 22.04 WSL2, GCC 11.4.0, QEMU 6.2.0 환경에서 [공식 Threads 테스트](src/tests/threads) **29개 중 29개**를 통과했다. 아래 두 항목은 전체 테스트에 포함된다.

| 테스트 | 초기 | 최종 |
| --- | ---: | ---: |
| Alarm Clock | 5/6 | 6/6 |
| MLFQS | 2/9 | 9/9 |

공식 테스트 관련 파일 64개를 유지했다. 별도 `priority-lifo` 시험에서는 스레드 16개의 실행 순서를 확인했다.

## 빌드 및 테스트

32비트 x86 빌드 환경과 QEMU, Pintos 도구가 준비된 Linux 환경에서 저장소 루트를 기준으로 실행한다.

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
