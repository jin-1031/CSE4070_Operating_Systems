# CSE4070 Operating Systems — Pintos

2026년 2학기 운영체제 수업에서 C로 구현한 Pintos 개인 프로젝트 4개를 정리했다. 사용자 프로그램 실행부터 CPU 스케줄링, 가상 메모리, 파일 시스템까지 단계별로 커널을 확장했다. 각 폴더에는 해당 과제의 소스와 상세 README가 들어 있다.

| 프로젝트 | 주요 구현 | 테스트 결과 |
| --- | --- | --- |
| [1. User Programs](Project1/README.md) | 인자 전달, 시스템 콜, 프로세스 동기화 | User Program **80/80** |
| [2. Threads](Project2/README.md) | Alarm Clock, 우선순위 기부, Aging, MLFQS | Threads **29/29** |
| [3. Virtual Memory](Project3/README.md) | 지연 적재, 스택 확장, 페이지 교체, 스왑, 파일 매핑 | 로컬 **113/113**, 학교 서버 VM **16/16** |
| [4. File System](Project4/README.md) | 파일 확장, 하위 디렉터리, 버퍼 캐시, 동시 접근 제어 | 전체 **125/125**, 학교 서버 자동 채점 **100%** |

## 개발 환경

- **언어와 도구** — C, GCC, GNU Make, Git
- **실행 환경** — Linux, WSL2, QEMU (`qemu-system-i386`), 학교 Linux 서버
- **검증 방법** — Pintos 공식 테스트, 기능별 추가 시험, 버퍼 캐시 적용 전후 디스크 I/O 비교

## 프로젝트별 구현과 문제 해결

### 1. User Programs — 자식 프로세스의 종료 상태 보존

자식이 먼저 종료되면 부모가 `wait()`를 호출할 때 자식의 스레드 구조체가 이미 해제될 수 있다. 부모가 확인해야 하는 실행 파일 적재 결과와 종료 상태를 `child_info`에 분리했다. `exec()`는 `load_sema`로 적재 결과를 기다리고, `wait()`는 `wait_sema`로 종료를 확인한다.

시스템 콜에서는 사용자 주소의 범위와 매핑 여부를 검사한다. 프로세스별로 파일 디스크립터를 관리하고 종료 시 열린 파일을 정리한다.

[프로세스 관리](Project1/src/userprog/process.c) · [시스템 콜](Project1/src/userprog/syscall.c)

### 2. Threads — 깨우는 시점과 실행 순서

`timer_sleep()`의 반복 대기를 없애고 지정된 시각까지 스레드를 차단했다. 초기 Alarm Clock 테스트에서 실패한 `alarm-priority`를 추적해, 동시에 깨어난 스레드가 준비 큐에서 선택되는 순서까지 점검했다. 우선순위가 높은 스레드가 잠금을 기다리는 경우에는 잠금 보유자에게 우선순위를 전달하고, 잠금을 해제할 때 남은 기부 관계를 반영한다.

BSD 방식의 MLFQS에서는 17.14 고정소수점 연산을 사용했다. 매 틱의 CPU 사용량 증가, 매초의 부하 및 CPU 사용량 갱신, 4틱마다의 우선순위 재계산을 구분했다. 계산식과 갱신 조건을 보완한 뒤 MLFQS 테스트 통과 수가 **2/9에서 9/9**로 늘었다.

[타이머](Project2/src/devices/timer.c) · [스케줄러](Project2/src/threads/thread.c) · [동기화](Project2/src/threads/synch.c)

### 3. Virtual Memory — 프레임 확보와 페이지 복구

보조 페이지 테이블에 데이터의 원본 위치를 등록하고 실제 접근 시 페이지를 적재한다. 빈 프레임이 부족하면 Clock 알고리즘으로 교체 대상을 고른다. 수정되지 않은 실행 파일 페이지는 원본에서 다시 읽고, 변경된 메모리 매핑 파일 페이지는 파일에 기록한다.

코드 검토 중 최초 할당 실패와 프레임 테이블 조회 사이에 다른 프로세스가 마지막 프레임을 반환할 수 있음을 확인했다. 이때 메모리 부족으로 잘못 판단하지 않도록 할당을 한 번 더 시도한다. 디스크 I/O 중에는 교체 대상을 고정하고 전역 프레임 테이블 잠금을 해제한다.

[페이지 관리](Project3/src/vm/page.c) · [프레임 교체](Project3/src/vm/frame.c) · [스왑](Project3/src/vm/swap.c)

### 4. File System — 파일 확장 실패와 캐시 데이터 관리

직접 포인터 123개와 단일·이중 간접 포인터를 사용해 떨어져 있는 섹터도 한 파일에 할당한다. 확장 도중 공간이 부족하면 새로 확보한 데이터 블록과 인덱스 블록을 회수한다. 1 MiB 디스크에서 초기 데이터 생성 후, 재부팅 및 경계값 시험 후, 할당 실패 처리 후의 할당 비트맵을 비교했다. 세 시점 모두 사용 중인 섹터는 **511개**였고 비트맵도 일치했다.

64개 섹터를 관리하는 버퍼 캐시에 Clock 교체, 지연 쓰기, 비동기 선행 읽기를 적용했다. 파일 삭제 후 같은 섹터를 다른 파일이 재사용할 때 이전 데이터가 뒤늦게 기록되는 문제를 막기 위해 섹터를 반환하기 전에 캐시 항목을 무효화한다.

[블록 할당](Project4/src/filesys/inode.c) · [디렉터리](Project4/src/filesys/directory.c) · [버퍼 캐시](Project4/src/filesys/cache.c) · [섹터 반환](Project4/src/filesys/free-map.c)

## 테스트 및 성능 측정

첫 표의 수치는 각 과제의 개발 및 제출 당시 결과다. 후속 프로젝트에는 이전 기능의 회귀 테스트가 포함되므로 통과 건수를 합산하지 않았다.

### 버퍼 캐시 적용 전후 비교

QEMU에서 동일한 4 MiB 초기 파일 시스템 이미지를 복제하고 같은 사용자 프로그램과 난수 시드(4070)를 사용했다. 조건별로 적용 전후 각각 3회 실행했다. 종료 시 변경 데이터를 디스크에 기록하는 작업까지 포함했으며, 각 조건의 디스크 접근 횟수는 세 번 모두 같았다.

| 접근 조건 | 적용 전 I/O | 적용 후 I/O | 감소율 | 전체 실행 시간 변화(틱, 중앙값) |
| --- | ---: | ---: | ---: | ---: |
| 동일 파일 반복 읽기 | 559 | 52 | 90.7% | 72 → 70 |
| 동일 섹터 반복 쓰기 | 560 | 37 | 93.4% | 74 → 66 |
| 순차 읽기 | 825 | 423 | 48.7% | 73 → 77 |
| 무작위 읽기 | 1,090 | 482 | 55.8% | 75 → 76 |
| 캐시 용량을 초과하는 순환 읽기 | 559 | 547 | 2.1% | 71 → 79 |
| 메타데이터 및 디렉터리 반복 접근 | 4,547 | 35 | 99.2% | 126 → 99 |

표의 I/O는 파일 시스템 장치에서 발생한 읽기와 쓰기 횟수의 합이다. 동일 섹터에 512번 쓰는 조건에서 **쓰기 횟수만 보면 512회에서 1회로 99.8% 감소**했다. 캐시 적용 후 읽기 36회를 포함한 전체 I/O는 37회였다.

실행 시간은 접근 방식에 따라 달랐다. 64개 캐시 항목을 초과하는 80개 섹터를 순환해서 읽을 때는 I/O가 2.1% 줄었지만 실행 시간은 71틱에서 79틱으로 늘었다.

## 빌드 및 테스트

32비트 x86 빌드 환경과 Pintos 실행 도구, QEMU가 준비된 Linux 환경에서 저장소 루트를 기준으로 실행한다. 아래 예시는 Project 4용이다. 다른 프로젝트는 표에 맞춰 첫 두 변수만 변경한다.

| 프로젝트 | `project` | `target` |
| --- | --- | --- |
| User Programs | `Project1` | `userprog` |
| Threads | `Project2` | `threads` |
| Virtual Memory | `Project3` | `vm` |
| File System | `Project4` | `filesys` |

```bash
project=Project4
target=filesys
export PATH="$PWD/$project/src/utils:$PATH"

make -C "$project/src/examples"
make -C "$project/src/$target"
make -C "$project/src/$target" -j1 check
```

Project 3과 4의 채점 결과는 같은 설정에서 다음 명령으로 확인한다.

```bash
make -C "$project/src/$target" grade
```

개별 테스트 결과는 대상 디렉터리의 `build/results`에, 채점 결과는 `build/grade`에 저장된다. Project 4의 [기본 빌드 설정](Project4/src/filesys/Make.vars)에서는 VM이 비활성화되어 있다. 가상 메모리 테스트는 Project 3에서 실행한다.

## 디렉터리 구조

각 프로젝트의 `src`는 독립적으로 빌드할 수 있는 소스 트리다. 아래는 과제별 핵심 디렉터리다.

| 소스 트리 | 주요 디렉터리 |
| --- | --- |
| [Project1/src](Project1/src) | `userprog/` 프로세스와 시스템 콜, `lib/user/` 사용자 라이브러리 |
| [Project2/src](Project2/src) | `threads/` 스케줄링과 동기화, `devices/` 타이머 |
| [Project3/src](Project3/src) | `vm/` 가상 메모리, `userprog/` 페이지 폴트 처리 |
| [Project4/src](Project4/src) | `filesys/` 파일 시스템과 캐시, `tests/filesys/` 기능 및 영속성 테스트 |
