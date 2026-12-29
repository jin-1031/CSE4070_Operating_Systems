# Pintos Project 1 — User Programs

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/userprog)

## 개요

Pintos에서 사용자 프로그램을 실행할 수 있도록 초기 스택을 구성하고 시스템 콜을 구현했다. 커널은 사용자 프로그램이 넘긴 주소를 검사하고, 프로세스마다 열린 파일과 자식 프로세스의 상태를 관리한다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 인자 전달 | 명령행을 분리해 사용자 스택에 문자열과 포인터를 배치하고 정렬을 맞춘 뒤 `argv`, `argc`, 반환 주소를 구성한다. | [process.c](src/userprog/process.c) |
| 프로세스 제어 | `halt`, `exit`, `exec`, `wait`를 처리하고 부모와 자식 간에 적재 결과와 종료 상태를 전달한다. | [process.c](src/userprog/process.c), [thread.h](src/threads/thread.h) |
| 사용자 메모리 | `is_user_vaddr()`와 `pagedir_get_page()`로 사용자 주소 범위와 매핑 여부를 검사한다. | [syscall.c](src/userprog/syscall.c) |
| 파일 관리 | 표준 입력은 0, 표준 출력은 1을 사용한다. 일반 파일은 프로세스별 디스크립터로 관리하며 종료 시 정리한다. | [syscall.c](src/userprog/syscall.c) |
| 추가 시스템 콜 | `fibonacci`와 `max_of_four_int`를 추가하고 네 인자를 전달하는 `syscall4`를 구현했다. | [사용자 라이브러리](src/lib/user/syscall.c) |

파일 관련 시스템 콜로 `create`, `remove`, `open`, `filesize`, `read`, `write`, `seek`, `tell`, `close`를 지원한다. 파일 시스템 접근은 잠금으로 보호하며, 실행 중인 파일의 쓰기 제한은 프로세스가 종료될 때 해제한다.

## 문제 해결

### 자식이 먼저 종료되는 경우

부모가 `wait()`를 호출할 때 자식의 스레드 구조체가 이미 해제된 경우가 있었다. 자식의 실행 파일 적재 결과와 종료 코드를 부모와 자식이 공유하는 `child_info`에 옮겼다.

- `exec()`는 `load_sema`에서 기다린 뒤 `load_success`를 읽는다. 스레드 생성에 성공해도 파일 적재에 실패하면 부모에게 실패를 알린다.
- `wait()`는 `exited`를 먼저 확인한다. 자식이 실행 중일 때만 `wait_sema`에서 기다리고, 이미 종료했다면 바로 `exit_status`를 읽는다. 같은 자식을 두 번 기다리는 요청은 `waited`로 걸러낸다.

## 검증 결과

[User Programs 테스트](src/tests/userprog)에서 **80개 중 80개**를 통과했다.

`additional`에 네 정수를 전달하면 첫 인자의 피보나치 수와 네 인자의 최댓값을 차례로 출력한다.

```text
additional 10 20 62 40
55 62
additional: exit(0)
```

## 빌드 및 테스트

[개발 환경](../README.md#빌드-및-테스트)을 갖춘 뒤 저장소 루트에서 실행한다.

```bash
export PATH="$PWD/Project1/src/utils:$PATH"
make -C Project1/src/examples
make -C Project1/src/userprog
make -C Project1/src/userprog -j1 check
```

개별 결과는 `Project1/src/userprog/build/results`에서 확인한다.
