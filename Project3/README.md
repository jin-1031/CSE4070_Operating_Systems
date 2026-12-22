# Pintos Project 3 — Virtual Memory

[제출 당시 소스](src)는 Project 2의 스레드 및 사용자 프로그램 구현에 가상 메모리를 추가한 버전이다. 이후 파일 시스템 변경이 포함된 버전은 [Project 4](../Project4/README.md)에 있다.

## 페이지 접근과 메모리 관리

1. [process.c](src/userprog/process.c)에서 실행 파일의 페이지 정보를 등록한다. 실제 내용은 해당 주소에 처음 접근할 때 적재한다.
2. [exception.c](src/userprog/exception.c)의 페이지 폴트 처리 경로에서 [vm_fault()](src/vm/page.c)를 호출한다. 등록된 페이지가 없으면 사용자 스택 포인터와 접근 주소를 기준으로 최대 8 MiB 범위에서 스택 확장 여부를 결정한다.
3. [frame.c](src/vm/frame.c)에서 물리 프레임을 확보한다. 빈 프레임이 부족하면 Clock 방식으로 교체 대상을 고르고 사용 중인 프레임은 교체에서 제외한다.
4. [swap.c](src/vm/swap.c)는 디스크의 스왑 슬롯을 할당하고 페이지를 저장하거나 복원한다.

## 메모리 매핑 파일

[syscall.c](src/userprog/syscall.c)의 `mmap`과 `munmap`은 [page.c](src/vm/page.c)의 `vm_mmap()`과 `vm_munmap()`으로 연결된다. 매핑을 해제할 때 수정된 페이지의 파일 범위만 원본에 기록한다.

## 빌드 및 테스트

Pintos 실행 환경이 설정된 서버에서 저장소 루트를 기준으로 실행한다.

```bash
export PATH="$PWD/Project3/src/utils:$PATH"
make -C Project3/src/examples
make -C Project3/src/vm
make -C Project3/src/vm check
make -C Project3/src/vm grade
```

개별 테스트 결과는 `Project3/src/vm/build/results`에서 확인할 수 있다. 제출 당시 학교 서버의 VM 채점 대상 16개와 로컬 전체 테스트 113개가 각각 모두 통과했다.
