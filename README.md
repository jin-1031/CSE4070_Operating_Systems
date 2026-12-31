# CSE4070 Operating Systems — Pintos

2026년 2학기 운영체제 수업에서 C로 교육용 커널 Pintos를 확장했다.

| 프로젝트 | 주요 구현 | 테스트 결과 |
| --- | --- | --- |
| [1. User Programs](Project1/README.md) | 인자 전달, 시스템 콜, 프로세스 동기화 | User Program **80/80** |
| [2. Threads](Project2/README.md) | Alarm Clock, 우선순위 기부, Aging, MLFQS | Threads **29/29** |
| [3. Virtual Memory](Project3/README.md) | 지연 적재, 스택 확장, 페이지 교체, 스왑, 파일 매핑 | 로컬 **113/113**, 학교 서버 VM **16/16** |
| [4. File System](Project4/README.md) | 파일 확장, 하위 디렉터리, 버퍼 캐시, 동시 접근 제어 | 전체 **125/125**, 학교 서버 자동 채점 **100%** |

## 프로젝트별 구현

- **User Programs**에서는 자식의 종료 상태를 [`child_info`](Project1/src/userprog/process.c)에 따로 저장한다. 자식 스레드가 사라진 뒤에도 부모가 `wait()`로 결과를 읽을 수 있다.
- **Threads**에서는 [타이머](Project2/src/devices/timer.c)가 지정한 틱에 대기 중인 스레드를 깨우고, [스케줄러](Project2/src/threads/thread.c)가 유효 우선순위에 따라 다음 스레드를 선택한다.
- **Virtual Memory**에서는 실행 파일의 각 페이지에 처음 접근할 때 [페이지 폴트 처리 경로](Project3/src/vm/page.c)에서 데이터를 읽는다. 메모리가 부족하면 [Clock 알고리즘](Project3/src/vm/frame.c)으로 교체 대상을 고르고, 원본 파일에서 복원할 수 없는 데이터는 스왑에 저장한다.
- **File System**에서 [다단계 인덱스](Project4/src/filesys/inode.c)로 파일을 확장하고 [버퍼 캐시](Project4/src/filesys/cache.c)로 반복되는 디스크 접근을 줄였다. 1 MiB 디스크를 채워 할당 실패를 유도한 뒤 기존 파일의 내용과 섹터 할당 비트맵이 유지되는지 확인했다.

## 버퍼 캐시 측정 결과

Project 4에서 QEMU로 디스크 입출력 횟수와 실행 시간을 측정하였다. 동일한 4 MiB 디스크 이미지를 복제하고 사용자 프로그램과 난수 시드(`4070`)를 고정하여 조건별로 3회 실행하였다. 디스크 입출력 횟수는 종료 시점까지의 읽기와 쓰기를 합산한 값으로, 세 번 모두 같았다.

| 접근 조건 | 디스크 입출력 횟수 | 실행 시간 중앙값(틱) |
| --- | ---: | ---: |
| 동일 파일 반복 읽기 | 52 | 70 |
| 동일 섹터 반복 쓰기 | 37 | 66 |
| 순차 읽기 | 423 | 77 |
| 무작위 읽기 | 482 | 76 |
| 캐시 용량을 초과하는 순환 읽기 | 547 | 79 |
| 메타데이터 및 디렉터리 반복 접근 | 35 | 99 |

동일 섹터에 512번 쓰기를 요청한 경우 디스크 읽기는 36회, 쓰기는 1회였다. 순환 읽기에서는 캐시 용량 64개를 초과하는 80개 섹터에 반복해서 접근하였다.

## 빌드 및 테스트

Linux에서 32비트 x86용 GCC, GNU Make, Pintos 도구와 QEMU(`qemu-system-i386`)를 사용한다. 로컬 개발은 WSL2에서 진행했고, 학교 Linux 서버에서 테스트했다.

저장소 루트에서 실행한다. 아래 명령은 Project 4 기준이며, 다른 과제는 표에 따라 `project`와 `target`을 바꾸면 된다.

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

| 소스 트리 | 주요 디렉터리 |
| --- | --- |
| [Project1/src](Project1/src) | `userprog/` 프로세스와 시스템 콜, `lib/user/` 사용자 라이브러리 |
| [Project2/src](Project2/src) | `threads/` 스케줄링과 동기화, `devices/` 타이머 |
| [Project3/src](Project3/src) | `vm/` 가상 메모리, `userprog/` 페이지 폴트 처리 |
| [Project4/src](Project4/src) | `filesys/` 파일 시스템과 캐시, `tests/filesys/` 기능 및 영속성 테스트 |
