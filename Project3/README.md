# Pintos Project 3 — Virtual Memory

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/vm)

## 개요

[Project 2](../Project2/README.md)에서는 프로그램을 시작할 때 실행 파일의 내용을 미리 읽었다. 여기서는 페이지마다 파일 위치와 읽을 크기를 기록해 두고, 해당 주소에 처음 접근할 때 필요한 부분만 읽는다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 지연 적재 | 실행 파일의 페이지 정보를 보조 페이지 테이블에 등록하고 페이지 폴트가 발생하면 필요한 데이터를 읽는다. | [process.c](src/userprog/process.c), [exception.c](src/userprog/exception.c) |
| 스택 확장 | 등록된 페이지가 없으면 사용자 스택 포인터와 접근 주소를 검사해 최대 8 MiB 범위에서 스택을 확장한다. | [page.c](src/vm/page.c) |
| 프레임 교체 | Clock 방식으로 교체 대상을 찾고 사용 중인 프레임은 건너뛴다. 사용자 주소와 커널 주소의 접근 및 변경 비트를 함께 확인한다. | [frame.c](src/vm/frame.c) |
| 스왑 | 비트맵으로 슬롯을 관리한다. 4 KiB 페이지를 512바이트 섹터 8개에 저장하고 복원 후 슬롯을 반환한다. | [swap.c](src/vm/swap.c) |
| 메모리 매핑 | `mmap`과 `munmap`을 구현했다. 매핑 해제 시 수정된 페이지에서 파일 범위에 해당하는 바이트만 기록한다. | [syscall.c](src/userprog/syscall.c), [page.c](src/vm/page.c) |

## 문제 해결

### 프레임 할당을 한 번 더 시도하는 이유

[`allocate_frame()`](src/vm/frame.c)을 검토할 때 프레임 할당에 실패한 직후 다른 프로세스가 종료되는 경우를 고려했다. 교체 대상을 찾기 위해 목록을 잠그기 전에 그 프로세스가 마지막 프레임을 반환할 수 있다.

이 경우 목록에 교체할 프레임은 없지만 새로 할당할 메모리는 생긴다. 목록이 비었거나 교체 시도가 한도에 도달하면 잠금을 풀고 `try_free_frame()`을 한 번 더 호출한다.

### 교체할 페이지의 저장 위치

[`vm_page_write()`](src/vm/page.c)는 페이지를 다시 읽어 올 수 있는 위치에 따라 저장 여부를 결정한다.

- 원본과 같은 실행 파일 페이지는 버리고, 다음 접근 때 파일에서 다시 읽는다.
- `mmap`으로 연결한 페이지는 수정된 경우에만 원본 파일에 기록한다.
- 스택과 프로세스가 변경한 실행 파일의 데이터 페이지는 스왑에 저장한다.

디스크에 접근하는 동안에는 교체할 프레임을 고정하고 전역 프레임 테이블 잠금을 풀어 둔다. 저장에 실패하면 기존 매핑과 변경 비트를 복구한다.

## 검증 결과

| 환경 | 시험 범위 | 통과 |
| --- | --- | ---: |
| 로컬 | 전체 회귀 테스트 | **113/113** |
| 학교 서버 | [VM 채점 대상](src/tests/vm) | **16/16** |

[Project 4](../Project4/README.md)의 기본 파일 시스템 빌드에는 VM이 포함되지 않는다. 가상 메모리 동작은 아래 `src/vm` 빌드로 확인한다.

## 빌드 및 테스트

[개발 환경](../README.md#빌드-및-테스트)을 갖춘 뒤 저장소 루트에서 실행한다.

```bash
export PATH="$PWD/Project3/src/utils:$PATH"
make -C Project3/src/examples
make -C Project3/src/vm
make -C Project3/src/vm -j1 check
make -C Project3/src/vm grade
```

개별 결과는 `Project3/src/vm/build/results`에서 확인한다. 채점 결과는 `Project3/src/vm/build/grade`에 저장된다.
