# Pintos Project 4 — File System

Project 3의 가상 메모리 구현을 포함한 소스를 바탕으로 파일 시스템을 확장했다. [src](src)는 학교 서버에서 제출용으로 압축한 소스 635개를 그대로 담고 있다.

## 구현 내용

| 기능 | 동작 | 주요 코드 |
| --- | --- | --- |
| 파일 확장 | 직접 포인터 123개와 단일·이중 간접 포인터로 비연속 섹터를 관리한다. 파일 끝을 지나 쓰면 빈 구간을 0으로 채우고, 할당에 실패하면 새 블록을 회수한다. | [inode.c](src/filesys/inode.c), [free-map.c](src/filesys/free-map.c) |
| 하위 디렉터리 | 절대 경로와 현재 작업 디렉터리 기준의 상대 경로를 처리한다. 자식 프로세스는 부모의 작업 디렉터리를 상속한다. | [directory.c](src/filesys/directory.c), [filesys.c](src/filesys/filesys.c), [process.c](src/userprog/process.c) |
| 시스템 콜 | `chdir`, `mkdir`, `readdir`, `isdir`, `inumber`를 지원한다. | [syscall.c](src/userprog/syscall.c) |
| 버퍼 캐시 | 64개 섹터를 Clock 방식으로 교체한다. 변경된 섹터는 5초마다, 교체 전, 정상 종료 시 기록한다. 일반 파일의 다음 논리 블록은 별도 스레드가 미리 읽는다. | [cache.c](src/filesys/cache.c), [cache.h](src/filesys/cache.h) |

파일 확장 중에는 블록 매핑을 배타적으로 보호하고 데이터 기록이 끝난 뒤 길이를 갱신한다. 섹터를 반환할 때는 캐시 항목을 먼저 무효화한다. 이전 파일의 지연 쓰기가 같은 섹터를 재사용한 파일에 반영되는 것을 막기 위해서다.

## 빌드 및 테스트

Pintos 실행 환경이 설정된 학교 서버에서 저장소 루트를 기준으로 실행한다.

```bash
export PATH="$PWD/Project4/src/utils:$PATH"
make -C Project4/src/examples
make -C Project4/src/filesys
make -C Project4/src/filesys check
make -C Project4/src/filesys grade
```

결과 파일은 `Project4/src/filesys/build/results`와 `Project4/src/filesys/build/grade`에 생성된다.

## 제출 시점 검증 결과

학교 서버에서 실행한 `make grade`의 전체 점수는 **100.0%**였다.

| 테스트 그룹 | 획득 점수 / 배점 |
| --- | ---: |
| Filesys Extended — Functionality | 34 / 34 |
| Filesys Extended — Robustness | 10 / 10 |
| Filesys Extended — Persistence | 23 / 23 |
| Filesys Base | 30 / 30 |
| Userprog — Functionality | 108 / 108 |
| Userprog — Robustness | 88 / 88 |

위 수치는 Pintos 자동 채점 결과이며 보고서 점수와 버퍼 캐시 가산점은 포함하지 않는다.
