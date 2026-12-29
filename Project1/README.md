# Pintos Project 1 — User Programs

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/userprog)

## 개요

사용자 프로그램을 실행하고 시스템 콜을 통해 커널의 프로세스 관리와 파일 기능을 사용할 수 있도록 구현했다. 부모가 자식의 실행 결과를 확인하는 시점과 자식의 자원이 해제되는 시점을 분리했다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 인자 전달 | 명령행을 분리해 사용자 스택에 문자열과 포인터를 배치하고 정렬을 맞춘 뒤 `argv`, `argc`, 반환 주소를 구성한다. | [process.c](src/userprog/process.c) |
| 프로세스 제어 | `halt`, `exit`, `exec`, `wait`를 처리하고 부모와 자식 간에 적재 결과와 종료 상태를 전달한다. | [process.c](src/userprog/process.c), [thread.h](src/threads/thread.h) |
| 사용자 메모리 | `is_user_vaddr()`와 `pagedir_get_page()`로 사용자 주소 범위와 매핑 여부를 검사한다. | [syscall.c](src/userprog/syscall.c) |
| 파일 관리 | 표준 입력과 출력에 0과 1을 사용한다. 일반 파일은 프로세스별 디스크립터로 관리하며 종료 시 정리한다. | [syscall.c](src/userprog/syscall.c) |
| 추가 시스템 콜 | `fibonacci`와 `max_of_four_int`를 추가하고 네 인자를 전달하는 `syscall4`를 구현했다. | [사용자 라이브러리](src/lib/user/syscall.c) |

파일 시스템 콜은 `create`, `remove`, `open`, `filesize`, `read`, `write`, `seek`, `tell`, `close`를 지원한다. 파일 시스템 접근은 잠금으로 보호하며, 실행 중인 파일의 쓰기 제한은 프로세스가 종료될 때 해제한다.

## 문제 해결

### 자식이 먼저 종료되면 부모는 어디서 종료 상태를 읽는가?

자식의 스레드 구조체에만 종료 상태를 저장하면 부모가 `wait()`를 호출하기 전에 그 정보가 사라질 수 있다. 두 프로세스가 공유하는 정보를 `child_info`로 분리하고, 부모가 확인하는 두 사건에 각각 세마포어를 연결했다.

| 부모의 호출 | 기다리는 사건 | 동기화 수단 |
| --- | --- | --- |
| `exec()` | 자식의 실행 파일 적재 성공 여부가 결정됨 | `load_sema` |
| `wait()` | 자식이 종료 상태를 기록하고 종료를 알림 | `wait_sema` |

자식이 먼저 종료해도 부모는 남아 있는 공유 정보에서 종료 상태를 읽을 수 있다.

## 검증 결과

[User Programs 테스트](src/tests/userprog)에서 **80개 중 80개**를 통과했다.

추가 시스템 콜은 아래 입력으로 확인했다. 첫 번째 결과는 10번째 피보나치 수이고 두 번째는 네 입력값 중 최댓값이다.

```text
additional 10 20 62 40
55 62
additional: exit(0)
```

## 빌드 및 테스트

32비트 x86 빌드 환경과 QEMU, Pintos 도구가 준비된 Linux 환경에서 저장소 루트를 기준으로 실행한다.

```bash
export PATH="$PWD/Project1/src/utils:$PATH"
make -C Project1/src/examples
make -C Project1/src/userprog
make -C Project1/src/userprog -j1 check
```

개별 결과는 `Project1/src/userprog/build/results`에서 확인한다.
