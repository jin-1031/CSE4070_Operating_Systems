# Pintos Project 3 — Virtual Memory

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/vm)

## 개요

실행 파일의 페이지 정보를 먼저 등록하고 실제 접근 시 물리 메모리에 적재한다. 메모리가 부족하면 페이지의 원본과 변경 여부에 따라 복구 방법을 선택한다. [Project 2](../Project2/README.md)의 스레드 및 사용자 프로그램 구현을 포함한다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 지연 적재 | 실행 파일의 페이지 정보를 보조 페이지 테이블에 등록하고 페이지 폴트가 발생하면 필요한 데이터를 읽는다. | [process.c](src/userprog/process.c), [exception.c](src/userprog/exception.c) |
| 스택 확장 | 등록된 페이지가 없으면 사용자 스택 포인터와 접근 주소를 검사해 최대 8 MiB 범위에서 스택을 확장한다. | [page.c](src/vm/page.c) |
| 프레임 교체 | Clock 방식으로 교체 대상을 찾고 사용 중인 프레임은 건너뛴다. 사용자 주소와 커널 주소의 접근 및 변경 비트를 함께 확인한다. | [frame.c](src/vm/frame.c) |
| 스왑 | 비트맵으로 슬롯을 관리한다. 4 KiB 페이지를 512바이트 섹터 8개에 저장하고 복원 후 슬롯을 반환한다. | [swap.c](src/vm/swap.c) |
| 메모리 매핑 | `mmap`과 `munmap`을 구현했다. 매핑 해제 시 수정된 페이지에서 파일 범위에 해당하는 바이트만 기록한다. | [syscall.c](src/userprog/syscall.c), [page.c](src/vm/page.c) |

## 문제 해결

### 할당 실패 직후 다른 프로세스가 프레임을 반환하는 경우

코드 검토 중 빈 프레임 할당에 실패한 직후 다른 프로세스가 마지막 프레임을 반환할 가능성을 발견했다. 이때 프레임 목록이 비어 있어도 새로 할당할 수 있는 메모리가 있을 수 있다. `allocate_frame()`에서 메모리 부족으로 판단하기 전에 `try_free_frame()`을 한 번 더 호출하도록 했다.

### 페이지 교체 중 데이터 보존

교체 대상을 고정하고 전역 프레임 테이블 잠금을 해제한 뒤 디스크에 접근한다. 수정되지 않은 실행 파일 페이지는 원본에서 다시 읽고, 변경된 파일 매핑 페이지는 파일에 기록한다. 스택처럼 원본에서 복원할 수 없는 데이터는 스왑에 보존한다. 저장에 실패하면 기존 매핑과 변경 비트를 복구한다.

## 검증 결과

| 환경 | 시험 범위 | 통과 |
| --- | --- | ---: |
| 로컬 | 전체 회귀 테스트 | **113/113** |
| 학교 서버 | [VM 채점 대상](src/tests/vm) | **16/16** |

두 결과는 시험 범위가 달라 별도로 표시했다. 파일 시스템을 확장한 이후의 코드는 [Project 4](../Project4/README.md)에서 확인할 수 있다.

## 빌드 및 테스트

32비트 x86 빌드 환경과 QEMU, Pintos 도구가 준비된 Linux 환경에서 저장소 루트를 기준으로 실행한다.

```bash
export PATH="$PWD/Project3/src/utils:$PATH"
make -C Project3/src/examples
make -C Project3/src/vm
make -C Project3/src/vm -j1 check
make -C Project3/src/vm grade
```

개별 결과는 `Project3/src/vm/build/results`에서 확인한다. 채점 결과는 `Project3/src/vm/build/grade`에 저장된다.
