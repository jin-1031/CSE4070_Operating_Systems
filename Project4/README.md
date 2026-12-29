# Pintos Project 4 — File System

[전체 프로젝트](../README.md) · [소스 코드](src) · [테스트](src/tests/filesys)

## 개요

[Project 3](../Project3/README.md)의 소스를 바탕으로 파일 확장, 계층형 디렉터리, 버퍼 캐시를 구현했다. 제출한 소스 635개를 보존했다. 파일 시스템의 [기본 빌드 설정](src/filesys/Make.vars)에서는 VM이 비활성화되어 있다.

## 주요 구현

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 파일 확장 | 직접 포인터 123개와 단일·이중 간접 포인터로 비연속 섹터를 관리한다. 파일 끝을 지나 쓰면 빈 구간을 0으로 채우고, 할당에 실패하면 새 블록을 회수한다. | [inode.c](src/filesys/inode.c), [free-map.c](src/filesys/free-map.c) |
| 하위 디렉터리 | 절대 경로와 현재 작업 디렉터리 기준의 상대 경로를 처리한다. 자식 프로세스는 부모의 작업 디렉터리를 상속한다. | [directory.c](src/filesys/directory.c), [filesys.c](src/filesys/filesys.c), [process.c](src/userprog/process.c) |
| 시스템 콜 | `chdir`, `mkdir`, `readdir`, `isdir`, `inumber`를 지원한다. | [syscall.c](src/userprog/syscall.c) |
| 버퍼 캐시 | 64개 섹터를 Clock 방식으로 교체한다. 변경된 섹터는 5초마다, 교체 전, 정상 종료 시 기록한다. 일반 파일의 다음 논리 블록은 별도 스레드가 미리 읽는다. | [cache.c](src/filesys/cache.c), [cache.h](src/filesys/cache.h) |

## 문제 해결

### 디스크 공간이 부족할 때 기존 파일 보존

파일 확장 중에는 블록 매핑을 배타적으로 보호하고 데이터를 기록한 뒤 길이를 갱신한다. 공간이 부족하면 새로 할당한 데이터 블록과 인덱스 블록을 함께 회수한다. 1 MiB 디스크에서 초기 데이터 생성 후, 재부팅 및 경계값 시험 후, 할당 실패 처리 후의 비트맵을 비교했다. 세 시점 모두 사용 중인 섹터는 **511개**였고 비트맵도 일치했다.

### 삭제한 파일의 지연 쓰기 처리

삭제한 파일의 변경 데이터가 캐시에 남아 있으면 다음 기록 시점에 동일 섹터를 재사용한 파일을 덮어쓸 수 있다. `free_map_release()`에서 기존 접근이 끝난 뒤 캐시 항목을 무효화하고 섹터를 반환한다.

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

위 수치는 Pintos 자동 채점 결과이며 보고서 점수와 버퍼 캐시 가산점은 포함하지 않는다.

동일 섹터에 512번 쓰는 실험에서 종료 시 기록까지 포함한 디스크 쓰기 횟수는 512회에서 1회로 줄었다. 캐시 용량을 초과하는 순환 읽기에서는 실행 시간이 71틱에서 79틱으로 늘었다. [전체 실험 결과](../README.md#버퍼-캐시-적용-전후-비교)에서 6가지 접근 조건을 비교할 수 있다.

## 빌드 및 테스트

32비트 x86 빌드 환경과 QEMU, Pintos 도구가 준비된 Linux 환경에서 저장소 루트를 기준으로 실행한다.

```bash
export PATH="$PWD/Project4/src/utils:$PATH"
make -C Project4/src/examples
make -C Project4/src/filesys
make -C Project4/src/filesys -j1 check
make -C Project4/src/filesys grade
```

개별 결과는 `Project4/src/filesys/build/results`에서 확인한다. 채점 결과는 `Project4/src/filesys/build/grade`에 저장된다.
