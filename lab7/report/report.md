# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab7：同步互斥 |
| **报告人** | 2412979-单馨淼 2413015-孙若晴 2411356-华轩宁 |
| **记录日期** | 2026-12-11 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2411356-华轩宁 | 功能模块一：条件变量；Challenge 1：简化的死锁与重入探测。Lab6 合入后补接并验证了 Lab7 前置代码。 |
|  |  |
|  |  |


---

## 一、实验目的

1. 理解 uCore 中信号量、等待队列和调度器怎样配合，使内核线程能够睡眠和唤醒。
2. 掌握 Hoare 管程的执行权交接规则，实现条件变量的等待和通知。
3. 理解条件变量怎样为哲学家就餐提供等待与通知机制。
4. 根据线程与互斥资源之间的关系识别循环等待，检查临界区重入和互斥冲突。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2411356-华轩宁 | Codex | GPT-6.2 Sol | WSL、RISC-V GCC、QEMU，用于构建、串口调试和验证 |

---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

当线程暂时拿不到信号量资源时，`down()` 通过等待队列登记线程，再调用调度器切换出去。`up()` 释放资源并唤醒一个等待者，等待者重新具备运行资格，由调度器决定它何时取得 CPU。Lab7 在此基础上通过管程保护共享状态，并用条件变量控制线程何时让出和接回管程执行权。

哲学家就餐用同一套规则保护五个线程的共享状态，条件不满足的线程等待，邻居归还叉子后才有机会继续。Challenge 1 则记录线程持有和等待的互斥资源，检查一次新的申请是否会形成循环等待。

### 3.2 功能的逐步实现

1. **前序代码接入。** 实验依靠已有的中断处理、进程管理、睡眠唤醒和调度路径来运行内核线程。
2. **功能模块一：条件变量。** 复用信号量实现 `cond_wait()` 和 `cond_signal()`，规定等待者、发通知者和新进入者的交接顺序。
3. **功能模块二：哲学家就餐。** 课程要求通过模块一的接口，在相邻哲学家占用叉子时等待，并在归还叉子后检查哪些邻居可以继续。当前框架已有信号量版，管程版的三个函数待接入。
4. **功能模块三：同步基础设施。** 结合源码追踪线程从阻塞、唤醒到重新获得 CPU 的过程。
5. **扩展练习。** Challenge 1 分析选定互斥资源上的等待关系和临界区占用。Challenge 2 研究旧读者完成前如何保留旧版本数据。

---

## 四、实验内容与实现

### 功能模块一：条件变量

**负责人**　2411356-华轩宁

#### 模块功能描述

管程把共享数据与访问它的操作组织在一起，同一时间只允许一个线程在管程内执行。条件不满足时，线程通过条件变量让出管程，等待其他线程更新共享状态并通知它。以下接口供模块二的哲学家线程接入。

```c
// kern/sync/monitor.c
void cond_wait(condvar_t *cv);
void cond_signal(condvar_t *cv);
```

#### 最终提示词


```text
[PROMPT]
请在 uCore RISC-V Lab7 工程中完成我负责的功能模块一：实现并验证管程条件变量 cond_wait() 和 cond_signal()。

工程目录：E:\os-labs\OSgroup-lab3\lab7\code
课程说明：E:\os-labs\lab7\lab7流程.pdf，重点参考第 2、14 页。

先检查当前源码。已有实现符合要求的部分直接保留，发现缺项或实际问题时再修改。前置代码已接入，本次检查它能否支撑测试。模块二、模块三和 Challenge 2 由其他组员负责。

[RELY]
1. 阅读 kern/sync/monitor.c、monitor.h、sem.c 和 wait.c，确认条件变量、管程入口、等待队列和执行权交接的约定。
2. 阅读 kern/sync/check_sync.c，核对已有条件变量接口与模块二的衔接。
3. 查看 Makefile、tools/inject.py、tools/grade.sh 和 tools/test_lab7.c，确认课程评分怎样注入用例、原版 Test 1 检查哪些行为。

[GUARANTEE]
1. 保留现有函数签名、结构体、课程注释、评分脚本和组员的代码。修改集中在模块一。
2. 默认构建沿用课程评分路径。如果模块二尚未接入，先记录原版 make grade 的实际阻塞，再用隔离副本运行能够独立验证的部分。课程测试和临时改动留存各自的记录。
3. 代码和报告素材留在本地。只写实际执行的命令和观察到的结果。

[SPECIFICATION]
1. 按框架的 Hoare 管程规则交接执行权。有线程等待时，被通知的线程先继续，发通知的线程暂停。
2. cond_wait(cv) 在持有管程执行权时先登记等待者。若有暂停的通知者，优先通过 next 交还执行权，否则开放 mutex。随后在 cv->sem 上阻塞。被唤醒后直接接手管程，更新等待计数后返回。
3. cond_signal(cv) 在无人等待时保持状态原样。有等待者时只通知一人，发通知的线程在 next 上等待，接回执行权后更新 next_count。
4. 在 RISC-V 工具链和 QEMU 中运行原版 Test 1，核对空通知、两个等待者逐个唤醒、醒来的线程再次等待时的执行权交接。保存实际串口输出，并记录原版 make grade 的结果。
5. 若构建被组内依赖阻塞，记录首个报错的文件和函数。若课程启动参数无法进入 uCore，记录实测现象和隔离验证使用的启动命令。
6. 整理模块一的 Markdown 报告素材，包括功能、接口、实现思路、遇到的问题和修复、测试证据、改动文件、复跑命令及待联调事项。
```

#### 实现要求说明 specification

- `cond_wait()` 先登记等待者，再交出管程执行权并在条件变量上睡眠。被通知后直接在管程内继续，返回前更新等待人数。
- `cond_signal()` 在无人等待时保持状态原样。有等待者时只通知一人，让被通知者先继续，发通知者等对方离开管程或再次等待后再恢复。
- 保持函数签名、现有结构体和课程测试。模块一的 `lab7` 注释保留，学号记为 `2411356`。

#### 实现思路

`cond_wait()` 先增加 `cv->count`，表示有新的线程等待。若 `next_count > 0`，说明有发通知者暂时交出了管程，于是通过 `next` 把执行权交还给它。否则释放外部线程使用的入口 `mutex`。随后通过 `down(&cv->sem)` 等待，恢复执行后减少 `cv->count`。

`cond_signal()` 在 `cv->count == 0` 时直接返回。否则增加 `next_count`，通过 `up(&cv->sem)` 通知一个等待者，再通过 `down(&monitor->next)` 暂停自己。等被通知者离开管程或再次等待，发通知者从 `next` 返回，减少 `next_count`。模块二接入时，退出管程也应遵循同一条优先规则，有暂停的发通知者就交给 `next`，否则释放 `mutex`。

#### 实现迭代过程

##### 第一阶段：对齐条件变量的交接顺序

根据 `monitor.h` 和 Test 1，先确定「通知者暂停、等待者先接手」的行为，再分别实现等待、空通知和有效通知。一次通知只唤醒一人。被唤醒者再次等待时，原通知者也能恢复执行。

##### 第二阶段：运行原版条件变量测试

原版 `make grade` 在 `trap.c` 的前序代码处停止，构建尚未进入 QEMU。单项验证改用组内 Lab6 的隔离副本，接入本次同步源码，从原版 `tools/test_lab7.c` 原样取出 Test 1，并在启动线程调用，用于验证模块一的实际线程切换。

### Challenge 1：简化的死锁与重入探测

**负责人**　2411356-华轩宁

#### 模块功能描述

探测器记录显式登记的互斥锁的持有者和等待目标。线程即将阻塞时，沿等待关系检查新申请会不会形成环。临界区也可单独登记进入与退出，用于区分同线程重入和不同线程的互斥冲突。

```c
// kern/sync/lockdiag.c
void lockdiag_mutex_init(lockdiag_mutex_t *mutex, const char *name);
bool lockdiag_acquire(lockdiag_mutex_t *mutex);
void lockdiag_release(lockdiag_mutex_t *mutex);
bool lockdiag_region_enter(lockdiag_region_t *region);
void lockdiag_region_leave(lockdiag_region_t *region);

// kern/sync/lockdiag_demo.c
void lockdiag_demo(void);
```

#### 最终提示词

按本次实际下达的联合提示词，整理出本模块对应的要求。

```text
[PROMPT]
请在 uCore RISC-V Lab7 工程中完成我负责的 Challenge 1：实现并验证简化的死锁与重入探测。在核对模块一接口后，接入并验证 Challenge 1。

工程目录：E:\os-labs\OSgroup-lab3\lab7\code
课程说明：E:\os-labs\lab7\lab7流程.pdf，重点参考第 4、14 页。

先检查当前源码。已有实现符合要求的部分直接保留，发现缺项或实际问题时再修改。前置代码已接入，本次检查它能否支撑测试。模块二、模块三和 Challenge 2 由其他组员负责。

[RELY]
1. 阅读 kern/sync/check_sync.c、lockdiag.c、lockdiag.h 和 lockdiag_demo.c，核对探测范围、测试入口及现有调试选项。
2. 阅读 kern/sync/sem.c、wait.c、kern/process/proc.c 和 kern/schedule/sched.c，确认线程阻塞、唤醒和执行权转交的路径。
3. 阅读 kern/debug/kmonitor.c，核对进入内核调试监视器的条件及实际交互方式。查看 Makefile 和 tools/grade.sh，核对构建参数与课程评分路径。

[GUARANTEE]
1. 保留现有函数签名、结构体、课程注释、评分脚本和组员的代码。修改集中在 Challenge 1 的实现和调试用例。
2. 默认构建沿用课程评分路径。仅在显式打开调试选项时启动 Challenge 1 演示；交互式监视器使用单独选项启用。
3. 如果模块二尚未接入，先记录原版 make grade 的实际阻塞，再用隔离副本运行能够独立验证的部分。课程测试和临时改动留存各自的记录。
4. 代码和报告素材留在本地。只写实际执行的命令和观察到的结果。

[SPECIFICATION]
1. 对显式接入的互斥锁记录当前持有者、等待线程及其等待目标。在请求即将阻塞时沿等待关系检查是否成环。成环时打印线程 PID、锁名及持有者，并拒绝会闭合等待环的请求。
2. 正常竞争进入等待队列。释放锁时先清除队首线程的等待关系并转交所有权，再唤醒该线程；无人等待时清空所有权。
3. 区分同线程重复取得不可重入的锁、同线程重复进入临界区，以及另一线程试图进入已占用的临界区。拒绝异常进入时保留原持有者，正常退出后清除记录。
4. 用 LAB7_LOCKDIAG 启动自动演示。额外启用 LAB7_LOCKDIAG_MONITOR 后，先输出诊断并恢复本地中断状态，再进入 kmonitor()。用 help 的实际响应验证交互。
5. 在 RISC-V 工具链和 QEMU 中测试正常竞争、两线程循环等待及恢复、同线程重入、跨线程互斥冲突。说明探测只覆盖已接入的锁和临界区。
6. 分别记录自动用例、交互测试和原版评分的结果。若受组内依赖或启动参数阻塞，记录具体位置或现象，并给出隔离验证的复跑命令。
7. 整理 Challenge 1 的 Markdown 报告素材，包括功能、接口、实现思路、遇到的问题和修复、测试证据、改动文件、复跑命令及待联调事项。
```

#### 实现要求说明 specification

- 记录锁的持有关系和受阻线程的等待目标，分辨正常竞争、循环等待、同线程重入和不同线程的互斥冲突。
- 拒绝会形成等待环的申请，打印相关线程的 PID、锁名及当前持有者。释放时先更新持有关系，再唤醒等待者。
- 发现同线程重入或另一线程试图进入已占用的临界区时拒绝本次进入，保留原持有者。
- 用独立调试选项运行探测用例。交互模式在打印诊断并恢复本地中断状态后进入 `kmonitor()`，自动模式继续跑完全部用例。

#### 实现思路

申请已经被占用的锁时，从该锁的持有线程继续追踪它正在等待的下一把锁。若路径回到发起申请的线程，本次申请会闭合等待环。程序逐条打印环上的等待关系，再拒绝申请。若没有环，就登记等待边，并利用内核等待队列阻塞线程。

释放锁时，若已有等待者，就删除队首线程的等待边，把所有权交给它，再唤醒它。若队列为空则清空所有权。临界区探针在进入和退出时维护独立的占用记录，检测到异常会保留原持有者，避免把状态变成两个线程同时占用。

`check_sync()` 在启用 `LAB7_LOCKDIAG` 时先运行 `lockdiag_demo()`。同时启用 `LAB7_LOCKDIAG_MONITOR` 时，第一次异常会进入交互调试监视器。本实现跟踪显式登记的单持有者互斥资源和临界区，使用本地中断保护单核上的记录更新。

#### 实现迭代过程

##### 第一阶段：对齐源码和隔离基线

第一次把 Lab7 的 `sync.h` 一起复制到 Lab6 验证副本时，覆盖掉了 Lab6 VMM 依赖的 `lock_t`、`lock()` 和 `unlock()`。随后收窄复制范围，只移植本次需要的源码，并在验证副本接入 Lab7 的 `WT_KSEM` 声明。编译也发现框架只定义了 `bool` 类型，改用项目既有的 `0`、`1` 写法。 [首次构建记录](../../../verification/lab7-2411356/run.bTKhOvA1/first-overlay-build.log)

##### 第二阶段：验证诊断和串口交互

自动用例验证了正常竞争、循环等待、重入和互斥冲突。第一次交互时已经出现 `K>`，但 `help` 被拆成 `he` 和 `lp`。SBI 固件在暂无输入时返回负数，`getchar()` 只在控制台返回 0 时继续等待，因此 `readline()` 会提前结束。在 `kern/driver/console.c` 统一返回值后，重新进入调试监视器，完整输入 `help` 并得到命令列表。 [首次交互日志](../../../verification/lab7-2411356/run.bTKhOvA1/monitor-first-attempt.log)

---

## 五、测试与验证

### 功能模块一

| 检查 | 结果 |
|------|------|
| Lab7 目标文件编译 | `console.o`、`monitor.o`、`lockdiag.o` 和 `lockdiag_demo.o` 均通过 RISC-V GCC 编译。 [编译日志](../../../verification/lab7-2411356/run.bTKhOvA1/lab7-objects.log) |
| Lab6 隔离基线中的原版 Test 1 | 输出 `[Test 1] Condition Variable: PASS (50/50)`，覆盖空通知、一次唤醒一人和被唤醒者再次等待。 [串口日志](../../../verification/lab7-2411356/run.bTKhOvA1/condvar-qemu.log) |
| 前置代码接入前的 Lab7 正式 `make grade` | `trap.c:108` 和 `trap.c:113` 的 `interrupt_handler`、`exception_handler` 未接入，脚本在构建阶段打印 `0/100`，尚未启动 QEMU。 [接入前评分日志](../../../verification/lab7-2411356/run.bTKhOvA1/official-grade-final.log) |

### Challenge 1

| 测试场景 | 隔离基线中的实测结果 |
|----------|----------------------|
| 正常竞争 | 等待线程在锁释放后接手。测试结束后检查了两把锁的持有者和等待队列均已清空，并重新取得了锁 Y。 |
| 两线程循环等待 | PID 1 等待 PID 6 持有的 X，PID 6 等待 PID 1 持有的 Y。探测器报告循环并拒绝闭环申请，随后两线程能完成释放。 |
| 同线程重入 | 重复申请同一互斥锁和重复进入同一临界区均被识别。 |
| 不同线程互斥冲突 | 第二线程尝试进入时被拒绝，原持有者退出后临界区可以再次进入。 |
| 调试监视器 | 诊断后出现 `K>`，输入 `help` 返回命令列表。 |

自动版串口最后打印 `[lockdiag test] all cases: PASS`。交互版停在第一次异常处。 [自动用例日志](../../../verification/lab7-2411356/run.bTKhOvA1/challenge-qemu.log) · [交互日志](../../../verification/lab7-2411356/run.bTKhOvA1/monitor-qemu.log)

前面的 Test 1、Challenge 1 自动用例和调试监视器交互记录来自接入前的 Lab6 隔离副本。

### 前置代码接入后的联调

组仓库合入 Lab6 后，以 `d47b975` 为基线补接前置代码。范围包括启动页表、内存管理、进程管理、异常和系统调用、上下文切换及调度。保留 Lab7 的定时器、等待队列和信号量。时钟中断通过 `run_timer_list()` 推进定时器和调度节拍，用户态 `sleep()` 进入内核 `do_sleep()`，初始化线程调用 `check_sync()`。 [接入过程](prompt.md)

| 检查 | 结果 |
|------|------|
| Lab7 隔离副本，RR | 原版 Test 1 输出 `PASS (50/50)`，五个信号量版哲学家全部退出，Challenge 1 全部用例通过。`sleep` 完成 10 轮定时睡眠并通过内存回收检查。 [串口日志](../../../verification/lab7-prerequisites/run-xswi0m74/sleep-qemu.log) |
| Lab7 隔离副本，Stride | 启动选择 `stride_scheduler`，原版 Test 1、`sleepkill` 和内存回收检查通过，五个信号量版哲学家全部退出。 [串口日志](../../../verification/lab7-prerequisites/run-xswi0m74/sleepkill-qemu.log) |
| 接入后的 Lab7 原版 `make grade` | 构建已越过 `trap.c`，停在 `check_sync.c` 缺少 `phi_test_condvar`、`phi_take_forks_condvar` 和 `phi_put_forks_condvar` 的位置。脚本打印 `0/100`，尚未启动 QEMU。 [评分日志](../../../verification/lab7-prerequisites/run-xswi0m74/formal-grade.log) |
| 课程脚本的 QEMU 启动参数 | 在本机用隔离镜像单测课程脚本的 `-device loader` 时，OpenSBI 的下一跳地址为 `0x0`，未到达 uCore。相同镜像用 `-kernel bin/ucore.img` 可以启动并通过用例。 [课程参数启动日志](../../../verification/lab7-prerequisites/run-xswi0m74/grade-loader-qemu.log) |

隔离验证在已接入前置代码的 Lab7 副本上运行，临时跳过模块二并保留原版 Test 1。 [隔离验证脚本](../../../verification/lab7-prerequisites/run-xswi0m74/verify.sh)

```sh
bash /mnt/e/os-labs/verification/lab7-prerequisites/run-xswi0m74/verify.sh sleep
bash /mnt/e/os-labs/verification/lab7-prerequisites/run-xswi0m74/verify.sh sleepkill
```

模块二接入后，从当前的 `lab7/code` 复跑正式评分和调试构建。切换编译选项前先清理目标文件。

```sh
make grade
make clean
make DEFS=-DLAB7_LOCKDIAG
qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img -monitor none -no-reboot
make clean
make 'DEFS=-DLAB7_LOCKDIAG -DLAB7_LOCKDIAG_MONITOR'
qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img -monitor none -no-reboot
```

---

## 六、实验总结与收获

### 对操作系统的理解

#### 功能模块一对应的知识点

| 实验中的内容 | 对应的 OS 原理 | 联系与本次范围 |
|--------------|---------------|----------------|
| `cv->sem` 与 `cv->count` | 条件同步与等待队列 | 条件不满足时登记等待者，再使线程进入睡眠。 |
| `mutex`、`next` 与 `next_count` | 管程互斥与 Hoare 语义 | 管程内同一时刻只有一个执行者，通知发生时被通知者先接手。 |
| 信号量唤醒与 `schedule()` | 就绪和运行状态 | 唤醒使线程重新具有运行资格，调度器随后选择何时分给它 CPU。 |

#### Challenge 1 对应的知识点

| 实验中的内容 | 对应的 OS 原理 |
|--------------|---------------|
| 沿「等待线程 → 锁 → 持有线程」追踪 | 等待关系图。在本实验的单持有者资源模型里，回到出发线程意味着这次申请会构成等待环。 |
| 记录临界区持有者 | 互斥与重入。同一线程重复进入和不同线程争用同一区域分别诊断。 |
| 保存和恢复本地中断状态 | 单核临界区。记录更新期间阻止本地中断打断操作。 |

#### 重要但未在本次负责范围中实现或验证的知识点

多实例资源的死锁判断需要结合资源分配数量。多核同步需要原子操作与内存屏障。本次探测覆盖登记的锁和临界区，涉及普通计数信号量、条件变量内部信号量和持锁线程异常退出的恢复需要各自的处理机制。

### AI 协作开发的经验

模块一的提示词先约定谁在通知后取得执行权，再把行为拆成空通知、单次唤醒和再次等待三个可测场景。Challenge 1 的提示词明确要记录哪些持有关系、何时拒绝申请，以及进入调试监视器前怎样恢复中断状态。实际排查分别关注了 Lab6 与 Lab7 的头文件差异、工程的布尔类型约定，以及固件和内核对无输入状态的约定。通过保留正式评分原始日志和隔离测试日志，可以从结果中定位前序构建问题与本模块的运行行为。

## 功能模块二与 Challenge 2（2412979 单馨淼）

### 管程中的哲学家

模块一的条件变量负责交接管程，模块二决定谁可以拿叉。五名哲学家各有一个状态和一个条件变量。两把叉子的占用可以从相邻座位的状态推出，因此只有在本人处于 `HUNGRY` 且左右邻居都未进餐时，`phi_test_condvar` 才把本人改为 `EATING`。先改状态再通知，相当于在管程内一次分配两把叉子。后来的邻居会看到这次分配。

`phi_take_forks_condvar` 进入管程后登记饥饿并检查一次。能进餐的线程直接离开管程；其余线程在自己的条件变量上睡眠，醒来后检查状态。`phi_put_forks_condvar` 把本人改回 `THINKING`，依次检查左右邻居。若左邻被唤醒，模块一的 `cond_signal` 会暂停通知者，让左邻先执行。左邻离开管程时优先唤醒 `next` 上的通知者，后者才能继续检查右邻。这也解释了为什么两个退出点都要检查 `next_count`。

本题的 spec 是相邻座位不能同时进餐、拿不到两把叉子的线程睡眠、放叉后检查两个邻居。实现提示词据此写成“复用模块一的条件变量，指出每次状态改变发生在哪个管程临界区，并按现有的通知者优先队列退出管程”。一次申请两把叉子消除了持有一把再等待另一把的环路。框架按座位检查邻居，没有按饥饿时间排序，因此这四轮测试验证的是互斥和完成情况，长期公平性仍需单独的排队策略。

### Challenge 2 的版本发布与回收

读者先取得指针，再使用对象。若写者替换指针后立即释放旧对象，已取到旧指针的读者就会访问已释放的内存。RCU 把发布和回收分成两步，中间的宽限期允许旧读者完成。实验把这一原则应用到单核 ucore 的一个共享指针上。[Linux 内核 RCU 文档](https://docs.kernel.org/RCU/whatisRCU.html)

`rcu_read_lock` 在短暂关闭本地中断时读取指针和当前代号，并把该代读者数加一。它恢复中断后返回这对值，读者可以继续使用取得的版本。`rcu_replace` 用信号量串行化写者，在同一个关中断区间发布已初始化的新对象并切换代号。读者只能看到完整的旧组合或新组合。旧代仍有读者时，写者在 `drained` 上睡眠。最后一名旧读者调用 `rcu_read_unlock` 时唤醒写者，写者返回旧指针供调用方回收。发布后的读者记入另一代，可以在回收期间继续读新对象。写者持有写信号量直到宽限期结束，下一次发布才能安全复用计数槽。

本题的 spec 是读者在退出前可继续使用取得的版本，写者只需等待发布前的读者。实现提示词把这两项性质写成可观察的交错顺序：“保留两个旧读引用，另开写线程发布新对象，再持有一个新读引用。依次退出旧读区，检查何时允许回收。” 相比读写锁，读者和写者可以同时使用不同版本，代价是写者要保留旧对象。多核系统还需处理跨核的发布顺序，本实验用单核关中断保护指针和计数。

### WSL 验证与问题定位

在 `lab7/code` 下执行以下命令运行 Challenge 2。测试先取得两个旧读引用，写线程发布值 2。新读者读到 2 后，第一个旧引用退出；第二个旧引用仍能读到 1。第二个旧引用退出后，写线程释放旧对象，此时新读引用仍有效。最后在没有读者时再次替换指针，覆盖计数槽复用路径。

```sh
make clean
make -j6 DEFS=-DLAB7_RCU_TEST
qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img -monitor none -no-reboot
```

串口打印 `[RCU] old readers, late reader, reclamation and epoch reuse: PASS`。随后五名管程哲学家共打印 20 条进餐记录，五人全部退出，内核打印 `init check memory pass.`。

在 WSL 的源码副本上运行原版 `make grade`，编译和测试注入完成，串口停在 OpenSBI 的启动信息，两项均计 0 分。保留评分器生成的镜像，执行下面的命令更换加载方式，原版条件变量测试和哲学家管程测试分别打印 `PASS (50/50)`。这次复跑使用同一份二进制，问题定位在本机的启动路径，评分脚本保留原样。

```sh
qemu-system-riscv64 -machine virt -nographic -bios default -kernel /tmp/lab7_grade/bin/ucore.img -monitor none -no-reboot
```
