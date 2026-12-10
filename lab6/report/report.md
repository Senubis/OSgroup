# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab6：进程调度 |
| **报告人** | 2412979-单馨淼 2413015-孙若晴 2411356-华轩宁 |
| **完成日期** | 2026-12-10 |

### 小组分工

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2411356-华轩宁 | 前序实验代码补全、功能模块一：调度器框架准备、代码更新与理解 |
| 待补充 | 功能模块二：Round Robin 调度算法 |
| 待补充 | 功能模块三：Stride Scheduling 调度算法 |

---

## 一、实验目的

1. 理解 uCore 如何把通用调度流程与具体调度算法接起来。
2. 掌握进程控制块中运行队列、时间片和优先级等字段的作用。
3. 理解时钟中断如何触发时间片更新，以及内核如何借助 `need_resched` 安排进程切换。
4. 理解 Round Robin 和 Stride 如何通过同一组接口接入调度框架。

---

## 二、实验环境

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2411356-华轩宁 | Codex | GPT6.1-Sol | 协助补全前序代码、接入调度框架、验证框架行为及整理报告 |



---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

本组 Lab5 的 `schedule()` 扫描全局 `proc_list` 选择可运行进程。Lab6 增加了独立的运行队列与 `sched_class`。进程变为可运行时，框架通过调度类入队。运行期间，时钟中断把节拍交给调度类处理。需要重新调度时，`schedule()` 通过当前调度类选取下一进程，由 `proc_run()` 完成上下文切换。

### 3.2 功能的逐步实现

1. **功能模块一：调度器框架准备。** 补入前序实验代码，初始化 PCB 的调度字段，把时钟中断和进程切换接到调度类接口。
2. **功能模块二：Round Robin。** 使用链表维护可运行进程，通过时间片轮转让各进程依次执行。
3. **功能模块三：Stride Scheduling。** 使用斜堆选择当前 stride 最小的进程，并按优先级更新其 stride。

---

## 四、实验内容与实现

### 功能模块一：调度器框架准备、代码更新与理解

**负责人**　2411356-华轩宁

#### 模块功能描述

本模块完成流程书中的三项任务。任务一更新进程控制块初始化，任务二更新时钟中断处理，任务三分析和接通调度框架。涉及的主要函数如下。

```c
// kern/process/proc.c
static struct proc_struct *alloc_proc(void);

// kern/trap/trap.c
static void interrupt_handler(struct trapframe *tf);
void trap(struct trapframe *tf);

// kern/schedule/sched.c
void sched_init(void);
void wakeup_proc(struct proc_struct *proc);
void sched_class_proc_tick(struct proc_struct *proc);
void schedule(void);
```

#### 最终提示词

```text
[PROMPT]
```text
[PROMPT]
在本组的 uCore RISC-V Lab6 工程中完成「调度器框架准备、代码更新与理解」。
以本组 Lab5 的工作区代码为基线，先补齐 Lab6 依赖的 Lab2–5 功能，再实现模块一。
提交范围包括 PCB 初始化、时钟节拍接入、通用调度流程及报告中的框架分析。
RR 和 Stride 的具体算法由对应模块实现，模块一按现有接口接入。

[RELY]
1. 对照 Lab5 成品与 Lab6 模板中的前序实验标记。核对启动页表、物理页分配、 页表管理与 COW、进程管理、上下文切换、trap 入口和返回、系统调用及用户包装函数。
2. 阅读 kern/process/proc.h 和 proc.c，确认 proc_struct 字段、alloc_proc() 的调用方，以及 do_fork()、wakeup_proc() 和 proc_init() 之间的关系。
3. 阅读 kern/schedule/sched.h 和 sched.c，核对 run_queue、sched_class 的五个回调、idleproc 的特殊处理与 proc_run() 的切换职责。复用 list_init()、skew_heap_init()和 local_intr_save()/local_intr_restore()。
4. 阅读 kern/trap/trap.c、kern/driver/clock.c 和 kern/init/init.c，核对 IRQ_S_TIMER、ticks、need_resched 的使用及 sched_init()、proc_init()、clock_init() 的顺序。
5. 核对 Makefile、tools/grade.sh 和 user/priority.c。以本组 Lab5 已验证的启动参数
为参考，确认测试程序的运行时长和评分结束条件。

[GUARANTEE]
保持 Lab5 的 fork、exec、wait、COW 和 trap 返回行为，保留 Lab6 的计时与优先级调用。
用户包装函数按 RV64 寄存器约定传参，用户指针保留完整宽度。
新 PCB 完成初始化后保持未入队。运行中的进程与等待执行的进程通过调度框架转换，防止重复入队。睡眠和退出状态的进程不入队，idleproc 由框架按需兜底。
具体算法管理队列内部结构与时间片，通用框架只调用调度类回调。保存并恢复调用前的本地中断状态，兼容调用方进入调度前已经关中断的情况。
保留原有函数签名、课程标记、其他中断分支和评分检查。模块二、三的实现由组员接入。

[SPECIFICATION]
1. 移植前序代码。逐项检查模板依赖，复用 Lab5 对应实现并保留 Lab6 新增的结构体、
   头文件接口与系统调用。重点检查启动页表的临时低地址映射和后续清理、COW 页的复制与
   回收、U/S 态现场恢复，以及用户包装函数传入内核的参数宽度。
2. 完成任务一。在 alloc_proc() 成功分配 PCB 后保留前序字段初始化，将 rq 设为 NULL，
   用 list_init() 初始化 run_link，将 time_slice 设为 0，用 skew_heap_init() 初始化
   lab6_run_pool，再将 lab6_stride 设为 0、lab6_priority 设为 1。分配失败按原路径返回。
3. 完成任务二。在 IRQ_S_TIMER 中先用 clock_set_next_event() 设置下次时钟事件，随后
   增加 ticks。current 有效时调用 sched_class_proc_tick(current)。普通进程的节拍交给
   调度类。对于 idleproc，由框架设置 need_resched。返回用户态前由 trap() 检查该标志，空闲路径
   由 cpu_idle() 检查。保持每 100 个 tick 的诊断输出，评分结束安排在用户用例完成之后。
4. 完成通用调度流程。确认 sched_init() 在 proc_init() 前绑定默认调度类和初始化队列。
   wakeup_proc() 把可唤醒进程标为 PROC_RUNNABLE，清空 wait_state，并按框架规则入队。
   schedule() 保存并关闭本地中断，清除当前进程的 need_resched，只将仍可运行的普通
   当前进程重新入队。调用 pick_next()。有结果就调用 dequeue()，空队列选择 idleproc。
   累加目标进程的 runs，仅在目标发生变化时调用 proc_run()，最后恢复原中断状态。
5. 完成任务三。逐一说明五个回调的用途与调用时机，比较 Lab5 的全局进程链表和 Lab6
   的运行队列，解释 RR 的链表与 Stride 的斜堆各如何选进程。画出从时钟中断、节拍处理、
   need_resched 检查到切换的流程，补充 wait/exit 主动调度路径，并说明如何切换调度类。
6. 执行验证。优先检查 C 源码和框架中的唤醒、节拍、重新入队、空队列回退及中断恢复。
   工具链和正式调度类可用时再执行 RV64 构建、QEMU 的 priority 用例和 make grade。
   记录实际通过的检查、环境阻塞和待联调项目，课程评分以实际输出为准。
```

#### 实现要求说明 specification

| 场景 | 预期行为 |
|------|----------|
| 分配 PCB 成功 | `rq` 为 `NULL`，初始化链表和斜堆节点，`time_slice` 和 `lab6_stride` 为 0，`lab6_priority` 为 1 |
| 收到 `IRQ_S_TIMER` | 设置下一次时钟事件并增加 `ticks`。存在 `current` 时向调度框架转发节拍 |
| 将进程唤醒为可运行 | 清空 `wait_state`，由调度类将其他被唤醒的普通进程入队 |
| 执行 `schedule()` | 清除当前进程的 `need_resched`，仍可运行的普通进程可以重新入队，已睡眠或退出的进程跳过入队 |
| 存在可运行进程 | 通过 `pick_next()` 选取并通过 `dequeue()` 移除，目标发生变化时切换上下文 |
| 运行队列为空 | 选用 `idleproc`，它不加入普通运行队列 |

#### 实现思路

**任务一 · 更新进程控制块初始化**

`rq == NULL` 表示进程暂时没有所属运行队列。用 `list_init()` 把 `run_link` 初始化为自环，用 `skew_heap_init()` 清空节点的父子指针。剩余时间片初始为 0，由调度类在入队时分配。新进程从 `stride = 0` 和优先级 1 开始。

**任务二 · 更新时钟中断处理**

`IRQ_S_TIMER` 先调用 `clock_set_next_event()`，再增加 `ticks`。`current` 有效时调用 `sched_class_proc_tick(current)`。普通进程的节拍交给调度类，由其更新时间片并在需要时设置 `need_resched`。idle 的节拍由框架直接设置该标志，`cpu_idle()` 会据此重新检查运行队列。对于从 U 态进入的 trap，`trap()` 在返回前检查标志并决定是否调用 `schedule()`。

**任务三 · 理解调度框架**

| `sched_class` 接口 | 作用与调用时机 |
|--------------------|----------------|
| `init(rq)` | `sched_init()` 选定算法后初始化运行队列 |
| `enqueue(rq, proc)` | 唤醒其他普通进程，或重新调度仍可运行的当前普通进程时入队 |
| `dequeue(rq, proc)` | 从运行队列移除 `pick_next()` 选中的进程 |
| `pick_next(rq)` | 按当前策略选择下一进程，队列为空时返回 `NULL` |
| `proc_tick(rq, proc)` | 处理正在运行的普通进程的时钟节拍 |

Lab5 用 `proc_list` 记录全部已登记进程。Lab6 保留它用于进程管理，另用 `run_queue` 组织等待 CPU 的进程。`run_list` 支持 RR 的队尾插入和队首选择，`lab6_run_pool` 支持 Stride 用斜堆选择最小的 stride。队列同时记录进程数和时间片上限。五个函数指针使通用框架可以用相同的调用路径驱动两种算法。

`kern_init()` 完成内存和 trap 初始化后调用 `sched_init()`。后者初始化计时器链表，绑定 `default_sched_class`，设置 `rq` 和 `max_time_slice`，再调用调度类的 `init()`。之后才由 `proc_init()` 创建 idle 和 init，首次唤醒普通进程时运行队列已经可用。Stride 接入后，可以在 `sched_init()` 中绑定 `stride_sched_class`，并使用其五个回调完成相同流程。

```mermaid
flowchart TD
    A[时钟中断] --> B[重设时钟并累加 ticks]
    B --> C[向当前调度类转发节拍]
    C --> D{"返回用户态前需要调度？"}
    D -- 否 --> E[继续返回用户态]
    D -- 是 --> F[进入 schedule]
    G[主动等待或退出] --> F
    F --> H[清标志并将可运行的普通当前进程入队]
    H --> I{"选到下一进程？"}
    I -- 是 --> J[选中进程出队]
    I -- 否 --> K[选择 idle]
    J --> L[目标变化时调用 proc_run]
    K --> L
```

`schedule()` 在关中断期间更新队列，累加下一进程的 `runs`，最后恢复原中断状态。`proc_run()` 负责切换页表和内核上下文。等待和退出也可以主动进入这条调度路径。

#### 实现迭代过程

##### 第一阶段：补全前序代码

以本组 Lab5 工作区为基础，移植物理页分配、页表、COW、系统调用、进程管理和 trap 代码。用户端系统调用沿用 Lab5 的固定寄存器参数传递，避免模板中的 `lw` 截断 RV64 指针，补上 Lab6 的获取时间和设定优先级调用。

##### 第二阶段：接通调度器与时钟中断

在 Lab5 进程初始化的基础上补齐六个字段。把 Lab5 直接扫描全局进程链表的选择方式改为调用调度类，并把时钟中断从直接请求重调度改为转发节拍。用临时调度类验证真实框架代码里的入队、选取、出队和 idle 回退。

##### 第三阶段：整理启动与评分路径

沿用 Lab5 已验证的 `-kernel` 启动参数，并让普通运行、调试和评分共用启动选项。走查时发现旧评分分支会在 100 个 tick 时终止，但 `priority` 需要运行超过两秒。把评分结束移到 `init_main()` 打印内存检查通过之后。普通启动默认运行 `priority`，用户进程结束后回到 idle。

---

## 五、测试与验证

### 功能模块一 部分验证

| 检查 | 结果 | 结果范围 |
|------|------|----------|
| 宿主 GCC 语法检查 | 47 个 C 编译单元通过 | 检查 C 源码语法和声明 |
| 调度框架模拟 | 通过 | 使用临时调度类驱动 `sched.c`，覆盖唤醒入队、节拍转发、当前进程重新入队、idle 回退和恢复中断状态 |
| RV64 构建、QEMU 和 `make grade` | 待联调 | 当前会话访问 WSL 返回 `E_ACCESSDENIED`，正式 RR 和 Stride 调度类待组员接入 |

---

## 六、实验总结与收获

### 对操作系统的理解

#### 功能模块一 部分对应的知识点

| 实验中的内容 | 对应的 OS 原理 | 联系与本次范围 |
|--------------|---------------|----------------|
| `run_queue` 与 `PROC_RUNNABLE` | 就绪队列 | 从进程集合中单独组织等待 CPU 的进程，以便按策略插入和选择 |
| `proc_tick()` 与 `need_resched` | 时间片与抢占点 | 时钟节拍驱动时间片消耗，请求重调度后由 trap 返回路径处理 |
| `local_intr_save()` 与 `local_intr_restore()` | 单核临界区 | 在更新队列和选择下一进程期间保护调度状态 |
| `proc_run()` | 上下文切换 | 调度类选出目标，切换函数更新当前进程、地址空间和内核上下文 |

#### 重要但未在本次负责范围中实现或验证的知识点

多核调度还需要处理跨 CPU 的任务迁移、负载均衡和并发访问运行队列。本实验框架使用单个运行队列，依靠控制本地中断保护调度路径。

### AI 协作开发的经验

提示词按初始化、节拍、进程选择三段写出预期行为，便于逐段核对上一实验的代码和 Lab6 的接口。走查时发现了用户指针宽度和评分提前退出两个移植问题。宿主检查覆盖 C 语法和通用队列路径，实际切换、优先级效果和评分仍需要 QEMU 联调。
