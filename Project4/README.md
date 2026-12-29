# Pintos Project 4 — File System

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/filesys)

## 개요

파일을 만든 뒤에도 크기를 늘릴 수 있도록 inode 구조를 바꿨다. 하위 디렉터리와 상대 경로를 지원하고, 파일 데이터와 메타데이터를 같은 버퍼 캐시에서 관리한다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 파일 확장 | 직접 포인터 123개와 단일·이중 간접 포인터로 비연속 섹터를 관리한다. 파일 끝을 지나 쓰면 빈 구간을 0으로 채우고, 할당에 실패하면 새 블록을 회수한다. | [inode.c](src/filesys/inode.c), [free-map.c](src/filesys/free-map.c) |
| 하위 디렉터리 | 절대 경로와 현재 작업 디렉터리 기준의 상대 경로를 처리한다. 자식 프로세스는 부모의 작업 디렉터리를 상속한다. | [directory.c](src/filesys/directory.c), [filesys.c](src/filesys/filesys.c), [process.c](src/userprog/process.c) |
| 시스템 콜 | `chdir`, `mkdir`, `readdir`, `isdir`, `inumber`를 지원한다. | [syscall.c](src/userprog/syscall.c) |
| 버퍼 캐시 | 64개 섹터를 Clock 방식으로 교체한다. 변경된 섹터는 5초마다, 교체 전, 정상 종료 시 기록한다. 일반 파일의 다음 논리 블록은 별도 스레드가 미리 읽는다. | [cache.c](src/filesys/cache.c), [cache.h](src/filesys/cache.h) |

## 문제 해결

### 파일 확장 도중 디스크가 가득 찬 경우

인덱스 블록을 할당한 직후 데이터 블록을 확보하지 못하면 빈 인덱스 블록만 남을 수 있다. 확장에 실패하면 이번 요청에서 추가한 두 종류의 블록을 모두 반환한다. 다른 스레드가 쓰기 도중의 파일을 읽지 않도록 블록 매핑을 잠그고, 데이터를 모두 기록한 뒤 파일 길이를 갱신한다.

### 섹터 재사용과 지연 쓰기

파일 A를 삭제하고 그 섹터를 파일 B에 할당한 뒤에도 캐시에 A의 변경 내용이 남아 있다면, 다음 디스크 쓰기 때 B의 데이터를 덮어쓸 수 있다. [`free_map_release()`](src/filesys/free-map.c)는 `cache_invalidate()`로 해당 항목을 먼저 무효화한 뒤 비트맵에 섹터를 빈 공간으로 표시한다.

## 검증 결과

전체 테스트 **125개 중 125개**를 통과했다. 학교 서버에서 실행한 `make grade`의 자동 채점 결과는 **100.0%**였다.

| 테스트 그룹 | 획득 점수 / 배점 |
| --- | ---: |
| Filesys Extended — Functionality | 34 / 34 |
| Filesys Extended — Robustness | 10 / 10 |
| Filesys Extended — Persistence | 23 / 23 |
| Filesys Base | 30 / 30 |
| Userprog — Functionality | 108 / 108 |
| Userprog — Robustness | 88 / 88 |

자동 채점에는 보고서 점수와 버퍼 캐시 가산점이 포함되지 않는다.

### 추가 시험

1 MiB 디스크에 초기 데이터를 쓴 뒤 섹터 할당 비트맵을 저장했다. 재부팅과 파일 크기 경계값 시험을 마친 시점에 한 번, 디스크를 채워 파일 확장에 실패한 시점에 한 번 더 비트맵을 비교했다. 세 시점 모두 같은 511개 섹터가 사용 중이었다.

같은 섹터에 512번 썼을 때 종료 시점까지 실제 디스크에 기록한 횟수는 512회에서 1회로 줄었다. 캐시 용량을 초과하는 순환 읽기에서는 실행 시간이 71틱에서 79틱으로 늘었다. [전체 실험 결과](../README.md#버퍼-캐시-적용-전후-비교)에서 6가지 접근 조건을 비교할 수 있다.

## 빌드 및 테스트

[개발 환경](../README.md#빌드-및-테스트)을 갖춘 뒤 저장소 루트에서 실행한다.

```bash
export PATH="$PWD/Project4/src/utils:$PATH"
make -C Project4/src/examples
make -C Project4/src/filesys
make -C Project4/src/filesys -j1 check
make -C Project4/src/filesys grade
```

[기본 빌드 설정](src/filesys/Make.vars)에서는 VM이 꺼져 있다. VM 테스트는 [Project 3](../Project3/README.md)에서 실행한다.

개별 결과는 `Project4/src/filesys/build/results`에서 확인한다. 채점 결과는 `Project4/src/filesys/build/grade`에 저장된다.
