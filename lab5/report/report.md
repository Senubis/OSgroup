# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab5：用户程序 |
| **报告人** | 2412979-单馨淼 2413015-孙若晴 2411356-华轩宁 |
| **验证日期** | 2026-11-27 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2411356-华轩宁 | 功能模块一：用户态系统调用功能；功能模块二：创建并加载第一个用户进程 |
| 2412979-单馨淼 | 功能模块二联调、功能模块四、Challenge 第 2 题 |

---

## 一、实验目的

1. 理解 RISC-V 用户态程序如何通过 `ecall` 请求内核服务，并使用 `sret` 恢复执行。
2. 建立从内核启动到第一个用户程序运行的路径，理解进程控制块、内核栈和异常现场在首次切换中的作用。
3. 掌握 ELF 可执行文件的装载过程，理解程序段权限、BSS 清零、用户栈和页表切换的关系。
4. 实现父进程等待和回收子进程的路径，验证退出码写回、非法参数处理与资源回收。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2411356-华轩宁 | Codex | GPT6.1-Sol | AI 协助分析课程框架、实现代码、运行测试及整理报告 |


---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

Lab4 的内核线程始终运行在 S 态（内核态）。Lab5 需要先让一个内核线程拥有用户地址空间，再让它从 U 态（用户态）执行。用户程序需要打印、获取 PID 或等待子进程时，用 `ecall` 进入内核。内核把寄存器和返回地址保存到 `trapframe`，处理请求后再从这份现场恢复执行。**第一次进用户态与系统调用返回共用同一套恢复代码**，区别在于第一次使用的是装载器构造的新现场，系统调用使用的是刚从 CPU 保存下来的现场。

### 3.2 功能的逐步实现

1. **A：用户态系统调用。** 对齐用户库与内核的寄存器约定，补全异常入口、系统调用分发和返回逻辑。
2. **B：创建并加载第一个用户进程。** 从 `idleproc` 和 `initproc` 接上 `user_main`，加载 ELF 并准备用户现场。用户程序退出后，由父进程接收退出码并释放剩余的进程资源。

---

## 四、实验内容与实现

### 功能模块一：用户态系统调用功能

**负责人：** 2411356-华轩宁

#### 模块功能描述

主要入口和处理函数如下。异常入口 `__alltraps` 与返回宏 `RESTORE_ALL` 位于 `kern/trap/trapentry.S`，用户包装函数位于 `user/libs/syscall.c`。

```c
// kern/trap/trap.c
void exception_handler(struct trapframe *tf);

// kern/syscall/syscall.c
void syscall(void);
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
```

`exception_handler()` 识别用户态 `ecall`，`syscall()` 按调用号分发。各 `sys_*` 函数负责把寄存器里的参数交给内核接口，或直接完成获取 PID、打印字符、查看页表等操作。

#### 最终提示词

```text
[PROMPT]
实现 uCore RISC-V Lab5 功能模块一。先核对流程书、当前代码、前序实现和课程测试，
再修改指定工程并验证。Lab3 的异常和中断逻辑要接上用户态系统调用。

[RELY]
核对 trap.c、trap.h、trapentry.S 的异常分发与 trapframe 布局。
核对 syscall.c、syscall.h、unistd.h 和用户库的调用号及寄存器约定。
沿用 proc.h 的进程接口，以 test_lab5.c 和 inject.py 核对课程检查入口。

[GUARANTEE]
保持公开签名、系统调用号、现场布局和调用约定。
用户 ecall 返回值写入 a0，返回地址指向下一条指令。S 态和 U 态均能恢复现场。
非法调用号返回 -E_INVAL。正式修改保留课程测试、评分预期和原有标记。

[SPECIFICATION]
入口保存现场并把指针传给 trap(tf)。返回时按 SPP 设置 sscratch，恢复寄存器和原栈。
CAUSE_USER_ECALL 将 epc 前移 4 字节。syscall 读取 a0 及 a1 至 a5，查表并回填 a0。
实现九个包装函数。访问用户缓冲区前走工程的内存检查和复制接口。
优先执行课程内置检查。正式链接受其他模块阻塞时，保留输出并用隔离副本验证。
```

#### 实现要求说明 specification

| 场景 | 预期行为 |
|------|----------|
| 用户执行合法 `ecall` | 调整保存的 `epc`，执行对应内核处理函数，将结果写回 `a0` |
| 调用号越界或分发表项为空 | 返回 `-E_INVAL` |
| 异常处理后返回 U 态 | 恢复用户栈，`sscratch` 留下内核栈顶，供下次从 U 态进入异常使用 |
| 异常处理后返回 S 态 | 恢复原内核栈，`sscratch` 清零 |
| 系统调用收到用户指针 | 检查地址范围和所需访问权限，再通过既有接口读写 |

#### 实现思路

`SAVE_ALL` 用 `sscratch` 判断是否需要换到内核栈，把通用寄存器、`sstatus` 和 `sepc` 等存到 `trapframe`。进入 C 处理函数后，`trap()` 暂时把这份现场设为 `current->tf`。遇到用户 `ecall`，先将 `epc` 增加 4，再读取现场中的调用号和参数。分发时用完整的 64 位 `a0` 检查调用号范围，返回值也写回这份现场中的 `a0`。

返回时，`RESTORE_ALL` 根据 `sstatus.SPP` 判断目标特权级。返回 U 态前将内核栈顶写入 `sscratch`，返回 S 态前将它清零。原来的 `sp` 最后恢复。应用程序执行 `ecall` 时保存在 `sepc` 的地址就是这条指令的地址，因此需要在异常现场中推进 4 字节。Lab3 中的内核断点则根据指令编码跳过 2 或 4 字节。

#### 实现迭代过程

##### 第一阶段：核对调用约定并完成分发

原用户库的汇编用 `sd` 把 8 字节写到 4 字节的 `int` 中，还会在调用者参数不足时继续读满 5 个可变参数。根据检查结果改为显式绑定 `a0` 至 `a5`，将不用的参数置零，返回时按公开的 `int` 类型取值。内核保留原调用号，把越界和空表项统一处理为 `-E_INVAL`。

##### 第二阶段：核对返回现场并执行课程检查

课程注入的 `[Test Syscall] PASS` 覆盖 `getpid` 调用返回值、`epc` 从 `0x1000` 到 `0x1004`、空表项返回错误。另在隔离 QEMU 中执行真实用户态调用，检查高位非法编号。S 态补充探针连续执行压缩与普通断点，两条指令都恢复执行，随后检查 `sscratch == 0`。

### 功能模块二：创建并加载第一个用户进程

**负责人：** 2411356-华轩宁

#### 模块功能描述

本模块主要修改 `kern/process/proc.c`，并使用 `kern/mm/vmm.c` 和 `kern/mm/pmm.c` 的地址空间接口。

```c
static struct proc_struct *alloc_proc(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
static int init_main(void *arg);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
int do_wait(int pid, int *code_store);
```

`alloc_proc()` 初始化进程控制块与退出、等待和亲属关系字段。`kernel_thread()` 构造内核线程第一次执行所需的现场。`init_main()` 创建运行 `user_main()` 的线程，后者选定用户程序并调用装载路径。装载完成后，该线程经公共异常返回路径进入 U 态。子进程退出后，`do_wait()` 负责等候和回收。

#### 最终提示词

```text
[PROMPT]
实现 uCore RISC-V Lab5 功能模块二。完成从内核启动、选择 ELF、建立用户地址空间
到第一次进入用户态的链路，并实现等待和回收子进程。

[RELY]
核对 proc.c、proc.h、entry.S、switch.S、trapentry.S、pmm.c、vmm.c 和 elf.h。
复用 setup_pgdir、put_pgdir、find_proc、unhash_proc、remove_links 及用户程序选择宏。
核对 Makefile 的 TEST、TESTSTART、TESTSIZE，读取课程测试及预期输出。

[GUARANTEE]
保留签名和测试选择接口。正确处理 ELF 段范围、BSS、用户栈、页表权限和入口。
等待只针对直属子进程；退出码可写回；僵尸子进程只回收一次。
通过框架接口调用 do_fork、do_exit 等模块的函数，正式工程保留其任务占位。

[SPECIFICATION]
恢复 proc_init 所需的 Lab4 前置代码，接通 idleproc、initproc 与 user_main。
kernel_execve 将装载后的现场送入异常返回，经 sret 进入 U 态。
do_execve 检查输入，按引用计数释放旧地址空间；load_icode 验证并映射 PT_LOAD，
复制文件内容并清零 BSS，建立用户栈，处理失败清理。
do_wait 支持指定子进程和任一子进程，阻塞后重查，回收前写回退出状态。
实际编译并优先验证 hello、testbss、badarg、exit，再执行 make grade。
记录正式工程和临时联调副本的构建、运行与阻塞情况。
```

#### 实现要求说明 specification

| 场景 | 预期行为 |
|------|----------|
| 内核启动 | 建立 PID 0 的 `idleproc` 和 PID 1 的 `initproc`，由 `init_main()` 创建运行 `user_main()` 的线程 |
| 选择用户程序 | 默认加载 `exit`，课程构建通过 `TEST` 等宏指定程序 |
| 装载有效 ELF | 检查段地址与权限，复制文件内容，将 BSS 清零，建立用户栈并用 `sret` 进入用户态 |
| ELF 非法或装载途中失败 | 返回装载错误并回收已分配资源。若用户原地址空间已释放，调用 `do_exit()` |
| PID 非法或没有可等待的子进程 | 返回 `-E_BAD_PROC` |
| 退出码地址不可写 | 返回 `-E_INVAL` |
| 子进程仍在运行 | 父进程标记 `WT_CHILD` 后睡眠，唤醒时重新检查 |
| 子进程已变为僵尸 | 先写回退出码，再从哈希表和链表摘除，释放内核栈与进程控制块 |

#### 实现思路

`proc_init()` 初始化进程链表和哈希表，再通过 `kernel_thread()` 创建 `initproc`。新线程的函数和参数从 `s0`、`s1` 交给 `kernel_thread_entry`。随后 `init_main()` 创建运行 `user_main()` 的内核线程。`user_main()` 通过 Makefile 指定的符号找到嵌入内核镜像的 ELF。

内核发起 `exec` 时，`kernel_execve()` 使用进程内核栈顶部的现场。装载后它直接进入 `forkrets → __trapret → sret`。普通用户 `exec` 已经由 `ecall` 进入内核，因此使用本次异常保存的现场。用户传入的 ELF 镜像先复制到内核临时缓冲区，随后切回启动页表，并按引用计数清理旧地址空间。这样旧空间释放之后仍能读取新程序的文件字节。

`load_icode()` 检查 ELF 文件头、程序头表、`PT_LOAD` 的文件和虚拟地址范围，并确认入口落在可执行段的文件数据内。对每个装载页先清零，再复制其中对应的文件数据。只在内存中占位置的 BSS 因而自然保留为零。用户栈可读写，最低一页留空作为保护页。设置新现场的用户栈、入口与返回特权级后，更换 `satp`（记录当前页表根地址的寄存器），并刷新地址翻译。

`do_wait()` 只检查当前进程的直属子进程。`pid == 0` 时扫描直属子进程链表，指定 PID 时通过哈希表查询并核对父进程。在关中断期间完成状态检查和睡眠设置。退出方应当写入 `exit_code`、标记 `PROC_ZOMBIE` 并唤醒 `WT_CHILD` 状态的父进程。父进程醒来后再次检查，退出码复制成功才摘除并释放该子进程。

#### 实现迭代过程

##### 第一阶段：接回 Lab2、Lab3 和 Lab4 前置代码

Lab2 复用了物理页分配和 DTB 内存初始化。Lab4 接回了 `proc_init()`、`cpu_idle()`、`proc_run()`、`switch_to()`、`schedule()` 和基础页映射接口。Lab3 的异常入口与时钟中断接入本次的双特权级恢复路径。

迁移分配器时遇到 `free_area` 的声明冲突，原因是旧实现把它声明为文件内变量，Lab5 头文件已将其声明为外部变量。还发现 GCC 14 把整数地址直接传给 `kva2page()` 报为类型错误，补上显式指针转换。汇编器对 `fence.i` 要求启用 `Zifencei`，因此只在该处开启对应汇编扩展。

原课程镜像启动命令在本机 QEMU 显示的跳转地址为 `0x0`。隔离运行改用 `-kernel bin/ucore.img` 后，OpenSBI 交给内核的地址为 `0x80200000`。源码复用 Lab4 开启页表时的临时低地址映射，进入高地址内核后清除。Sv39 正常页表的中间项清除保留位，用户访问位设置在叶项，同时兼顾原 `check_pgdir()` 对一次性低地址软件测试映射的检查。隔离内核实际通过了两个页表自检。[RISC-V 官方特权级规范](https://docs.riscv.org/reference/isa/priv/supervisor.html)

##### 第二阶段：验证 ELF 装载、进入 U 态与子进程回收

检查到原 `mm_map()` 只用新段的起始地址找已有区域。如果新段从已有区域前面开始并延伸到其内部，检查可能漏掉重叠，随后触发插入断言。改为检查新段与已有区域的重叠关系。隔离探针先装载有效段，再传入重叠或越界的后续段，确认装载报错、暂用物理页回收，现有异常现场仍可继续使用。

正式工程已完成本模块源码编译，最终链接仍需要模块三、四提供的 `do_fork()`、`do_exit()`、`do_yield()` 和 `do_kill()`。对此，隔离副本临时提供了运行指定用例所需的最小行为，用来检查用户程序启动和父子进程交接。

---

### 功能模块四：进程退出、让出 CPU 和终止

**负责人** 2412979-单馨淼

模块二由 `proc_init() → init_main() → user_main()` 启动。已有的 `load_icode()` 按 ELF 的 `PT_LOAD` 建立用户映射，装入文件数据并留出清零的 BSS 和用户栈。它把入口和栈指针写进 `trapframe`，清除 `SSTATUS_SPP`。`kernel_execve()` 通过 `forkrets → __trapret → sret` 进入 U 态。本次把这条启动路径和模块四联调。用户程序退出后，`do_wait()` 负责收尾。

#### Spec 与提示词

| 接口 | 实现要求 |
|------|----------|
| `do_exit(error_code)` | 保护 `idleproc` 和 `initproc`。切回启动页表，最后一个引用释放用户地址空间。记录退出码和僵尸态，唤醒等待的父进程，把子进程交给 `initproc`，然后调度。 |
| `do_yield()` | 设置 `current->need_resched`，由用户态 trap 返回路径调用调度器。 |
| `do_kill(pid)` | 查找目标进程，设置 `PF_EXITING`。目标在可中断睡眠中时立即唤醒，由目标自己的等待或 trap 返回路径执行退出。 |

> 对照 Lab5 指导书，在 `proc.c` 的模块四标记处实现 `do_exit()`、`do_yield()` 和 `do_kill()`。结合已有的 `do_wait()`、`wakeup_proc()` 和 `trap()` 核对进程状态、兄弟链表、页表引用计数及中断临界区。保留原标记并填写 2412979。在 WSL 中用课程自带程序验证退出码、让出 CPU、可中断等待和资源回收。

#### 实现与联调

`do_exit()` 切回启动页表后才减少原 `mm` 的引用计数，防止正在使用的页表被释放。它在关中断时写入退出码、发布 `PROC_ZOMBIE`，再唤醒处在 `WT_CHILD` 的父进程。父进程在 `do_wait()` 中先确认子进程和写回地址，写回退出码后再摘除哈希和进程链表节点，释放子进程的内核栈和控制块。

退出进程会把子进程逐个交给 `initproc`，同时补齐父指针和相邻兄弟指针。移交的子进程已经是僵尸时，如果 `initproc` 正在等待，就唤醒它完成回收。被 `kill()` 标记的进程如果阻塞在 `do_wait()`，醒来后会以 `-E_KILLED` 退出，随后它的子进程沿同一条移交路径处理。

第一次跑 `spin` 和 `waitkill` 时，串口停在子进程进入死循环的位置，时钟计数仍在增长。检查 `IRQ_S_TIMER` 发现原实现只更新计数和下次中断时间。补上用户态时钟中断对 `need_resched` 的设置后，已有的 trap 返回路径会调度其他进程。父进程因此能继续执行，发出 `kill()` 并通过 `waitpid()` 回收目标。

### Challenge 第 2 题：首个用户程序何时预加载

用户程序在构建内核时已作为完整 ELF 被嵌入内核映像。Makefile 先用 `tools/user.ld` 生成 `obj/__user_<程序名>.out`，再用 `ld --format=binary` 把这些文件链接进内核的数据段。QEMU 启动并把内核映像放入内存时，这些 ELF 文件的字节就随内核一起进入内存。默认启动的 `exit` ELF 入口是 `0x800020`，而内核符号表中的 `_binary_obj___user_exit_out_start` 位于内核的 `.data` 段。

真正建立进程的用户映射发生在内核启动之后。`user_main()` 用 `KERNEL_EXECVE(exit)` 取得嵌入 ELF 的起始地址和大小。`load_icode()` 解析程序头，为 `PT_LOAD` 段分配并映射用户页，把 ELF 文件中的段数据复制到相应页，再建立用户栈。随后 `sret` 才把执行权交给用户入口。

Linux 的 `execve()` 按路径打开可执行文件，ELF 装载器把文件内容映射到进程地址空间。文件页可在访问时通过缺页处理取得。遇到动态链接的 ELF，`PT_INTERP` 指定的解释器还会装入所需的共享库。Lab5 用嵌入的静态用户程序和提前分配的用户页，省去了文件系统取程序、按需调页和动态链接，让实验集中在 ELF 装载与首次进入用户态。[Linux `execve(2)`](https://man7.org/linux/man-pages/man2/execve.2.html) · [Linux ELF 装载实现](https://github.com/torvalds/linux/blob/v6.12/fs/binfmt_elf.c#L329-L414)

## 五、测试与验证

### 功能模块一 部分验证

| 检查 | 结果 | 结果范围 |
|------|------|----------|
| 隔离副本的课程 Syscall 检查 | `[Test Syscall] PASS` | 检查 `epc` 前移、`getpid` 结果及空表项错误码 |
| 隔离 QEMU 运行 `hello` | `I am process 2.`、`hello pass.` | 用户态真实执行 `ecall`，并在返回后继续运行 |
| 隔离 QEMU 高位非法编号探针 | 通过 | 真实 U 态传入高位非零的非法编号，得到 `-E_INVAL` |
| 隔离 QEMU 内核异常探针 | 通过 | `c.ebreak` 和普通 `ebreak` 均恢复，检查 `sscratch == 0` |
| 隔离 QEMU 运行 `pgdir` | `pgdir pass.` | 输出用户代码 `ur-x`、栈 `urw-` 和内核映射 |

### 功能模块二 部分验证

| 检查 | 结果 | 结果范围 |
|------|------|----------|
| 隔离副本的课程 Process Create 检查 | `[Test Process Create] PASS` | 检查 `idleproc`、`initproc`、父子关系及初始上下文 |
| 隔离 QEMU 启动程序 | 指定 `hello` 与默认 `exit` 均运行 | 验证两种程序选择方式和首次进入 U 态 |
| 隔离 QEMU 运行 `testbss` | 零值检查通过；故意越界写入触发 `scause=0xf` | 子进程发生存储页故障后，父进程完成回收 |
| 隔离 QEMU 运行 `badarg` | `badarg pass.` | 检查非法 PID、不可写退出码地址及合法退出码 |
| 隔离 QEMU 运行 `exit` | `waitpid 3 ok.`、`exit pass.` | 检查退出码、重复等待以及无子进程的情况 |
| 隔离 QEMU 装载探针 | 拒绝越界与重叠 ELF，失败前后空闲页数一致 | 检查程序头表、段文件范围、映射重叠与失败回收 |
| 隔离 QEMU 用户态 `exec` | 非法指针得到 `-E_INVAL`，有效 ELF 替换后运行 `hello` | 原程序与新程序的 PID 均为 2 |

隔离 QEMU 的 `hello` 串口输出节选如下。

```text
[Test Process Create] PASS
[Test Syscall] PASS
kernel_execve: pid = 2, name = "hello".
Hello world!!.
I am process 2.
hello pass.
all user-mode processes have quit.
init check memory pass.
```

### B 组联调结果

2026-11-29 在 WSL Ubuntu 22.04、RISC-V GCC 10.2.0、QEMU 6.2.0 下验证。临时副本接入普通 `fork` 并使用课程的 `tools/inject.py` 注入检查。使用 `make build-<用例>` 生成指定镜像，通过 `qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img` 启动。

| 检查 | 串口结果 |
|------|----------|
| 课程内核检查 | Process Create、Syscall、Process Control 均为 `PASS` |
| `hello`、默认启动 | `hello pass.`，默认选中 `exit` 并输出 `exit pass.` |
| `yield` | 五次让出 CPU 后均继续执行，输出 `yield pass.` |
| `exit`、`badarg` | 验证退出码、重复等待和非法参数，输出 `exit pass.`、`badarg pass.` |
| `testbss` | 零值检查通过，程序故意越界写后产生 `scause=0xf`，父进程回收 |
| `spin` | `kill returns 0`、`wait returns 0`、`spin may pass.` |
| `waitkill` | `kill parent ok.`、`kill child1 ok.`，`initproc` 收完被移交的子进程 |

八次启动均输出 `all user-mode processes have quit.` 和 `init check memory pass.`。

### 正式工程构建与评分状态

| 命令 | 结果 | 结果范围 |
|------|------|----------|
| WSL 中运行 `make -j4` | 源码编译通过，最终链接缺少 `do_fork` | 当前正式工作区，待模块三合入 |

---

## 六、实验总结与收获

### 对操作系统的理解

#### 功能模块一 部分对应的知识点

| 实验中的内容 | 对应的 OS 原理 | 联系与本次范围 |
|--------------|---------------|----------------|
| `ecall` 和 `sret` | 特权级切换 | 用户程序经指定入口交给内核处理，完成后回到用户态 |
| `trapframe` 和 `sscratch` | 异常现场与栈切换 | 从用户进内核时使用内核栈，返回时恢复进程原来的寄存器与栈 |
| 系统调用分发表 | 用户和内核的调用约定 | 调用号、参数位置和返回值宽度需要两端一致 |
| 用户内存检查 | 内核和用户的访问边界 | 用户指针必须落在合法区域，且对应的实际页表允许所需访问 |

#### 功能模块二 部分对应的知识点

| 实验中的内容 | 对应的 OS 原理 | 联系与本次范围 |
|--------------|---------------|----------------|
| `PT_LOAD`、BSS、栈保护页 | 程序装载与内存保护 | 由 ELF 描述哪些字节要复制、哪些内存要清零以及各段权限 |
| `satp` 和 `sfence.vma` | 地址空间切换 | 更换页表根后使旧的地址翻译失效 |
| `forkrets` 与初始现场 | 进程首次执行 | 需要同时准备可执行映射、入口地址、栈和返回特权级 |
| `PROC_ZOMBIE`、`WT_CHILD`、`do_wait()` | 阻塞、唤醒与回收 | 退出方保留退出状态，父进程在等待路径中完成最后的回收 |

#### 重要但未在本次负责范围中实现或验证的知识点

课程框架在装载时分配程序和用户栈所需的物理页。按需分页、页面置换、写时复制和多核页表同步属于更完整的虚拟内存管理。

#### 功能模块四对应的知识点

| 实验中的内容 | 对应的 OS 原理 |
|--------------|----------------|
| `PROC_ZOMBIE` 与 `do_wait()` | 退出分为两个阶段。进程先释放地址空间，父进程再收取退出状态并释放控制块和内核栈。 |
| `WT_CHILD`、`WT_INTERRUPTED` | 把检查条件和置睡眠放在同一临界区，避免漏掉唤醒。可中断等待允许 `kill()` 让目标提前离开等待状态。 |
| `need_resched` | `yield()` 由进程主动请求调度，时钟中断为一直执行的用户进程提供抢占点。 |

在通用操作系统中，调度器可以根据优先级和运行队列选择下一任务。本实验只在全局进程链表中依次寻找可运行进程。按需分页在这里也没有实现，它与本实验直接分配用户页的区别见 Challenge 第 2 题。

### AI 协作开发的经验

#### 功能模块一 部分

提示词先约定函数签名、寄存器位置和课程测试预期，再把入口、分发、回填、恢复拆成可核对的步骤。阅读用户库时发现写回宽度和可变参数读取的问题。课程内置测试便于检查返回值和 `epc`，QEMU 的真实用户程序进一步验证了两端的调用约定。

#### 功能模块二 部分

提示词把首次启动、ELF 装载和父子进程等待分别规定成功与失败条件。实际出现编译和启动问题后，依次检查头文件声明、编译器输出、OpenSBI 跳转地址及串口日志。AI 协助完成前置整合、代码实现和验证。
