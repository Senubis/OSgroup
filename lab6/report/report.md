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
| 2412979-单馨淼 | 功能模块二：Round Robin 调度算法，Challenge 2：CFS 调度算法 |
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
| 2412979-单馨淼 | Codex | GPT-6 | WSL Ubuntu 22.04、RISC-V GCC 10.2.0、QEMU 6.2.0、GDB Multiarch |



---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

本组 Lab5 的 `schedule()` 扫描全局 `proc_list` 选择可运行进程。Lab6 增加了独立的运行队列与 `sched_class`。进程变为可运行时，框架通过调度类入队。运行期间，时钟中断把节拍交给调度类处理。需要重新调度时，`schedule()` 通过当前调度类选取下一进程，由 `proc_run()` 完成上下文切换。

### 3.2 功能的逐步实现

1. **功能模块一：调度器框架准备。** 补入前序实验代码，初始化 PCB 的调度字段，把时钟中断和进程切换接到调度类接口。
2. **功能模块二：Round Robin。** 使用链表维护可运行进程，通过时间片轮转让各进程依次执行。
3. **功能模块三：Stride Scheduling。** 使用斜堆选择当前 stride 最小的进程，并按优先级更新其 stride。
4. **Challenge 2：CFS。** 按进程权重折算实际运行时间，从斜堆中选择虚拟运行时间最小的进程。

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

### 功能模块二：Round Robin 调度算法

**负责人**　2412979-单馨淼

#### 模块功能描述

在 `kern/schedule/default_sched.c` 实现 `RR_init()`、`RR_enqueue()`、`RR_dequeue()`、`RR_pick_next()` 和 `RR_proc_tick()`，通过 `default_sched_class` 接到调度框架。轮转由队尾入队、队首取出和时钟节拍三步串起来。

#### 最终提示词

```text
[PROMPT]
在本组 uCore RISC-V Lab6 中完成模块二。在 kern/schedule/default_sched.c
的 lab6 function2 标记处实现 RR_init、RR_enqueue、RR_dequeue、
RR_pick_next、RR_proc_tick，将标记中的 YOUR CODE 替换成 2412979，
以名称 RR_scheduler 定义并注册 default_sched_class。

[RELY]
对照 sched.h、sched.c、proc.h、libs/list.h、tools/test_lab6.c 和指导书。

[GUARANTEE]
沿用现有 run_queue、proc_struct、list_* 和 le2proc 接口。
idle 交给现有框架，选中进程的出队由 schedule() 负责。

[SPECIFICATION]
RR_init 初始化空双向循环链表和进程计数，并提供 MAX_TIME_SLICE 默认值。
RR_enqueue 断言进程尚未入队，在哨兵之前插入尾节点。剩余时间片在
(0, max_time_slice] 内时保留，否则重新分配 max_time_slice。
同步设置 proc->rq 并增加 proc_num。
RR_dequeue 断言队列归属和链表状态，用 list_del_init 摘下并复位节点，
清空 proc->rq 并减少 proc_num。
RR_pick_next 在空队列返回 NULL，否则只读队首，用 le2proc 返回 PCB。
RR_proc_tick 每次只递减正的 time_slice，减到零就设置 need_resched。

用 WSL 编译和运行课程 make grade，再用 QEMU 的 priority 观察调度。
若完整评分缺少其他模块的实现，保留并说明原版输出，在 WSL 临时副本
验证现有 RR 断言，不修改仓库里的课程测试。
```

#### 实现要求说明 specification

规格按 `sched_class` 的五个回调写明各自更新的状态和返回结果。提示词据此列出空队列、重复入队、有效时间片和耗尽时间片的处理方式。

| 回调 | 实现 |
|------|------|
| `RR_init` | 初始化链表哨兵，将 `proc_num` 置零，默认时间片为 5 个节拍。 |
| `RR_enqueue` | `list_add_before()` 在哨兵前插入。首次入队、时间片耗尽或剩余值越界时补足时间片，提前让出的进程保留有效余额。 |
| `RR_dequeue` | 用 `list_del_init()` 把节点恢复为自环，同时清空 `rq` 并递减计数。断言检查重复入队和错误出队。 |
| `RR_pick_next` | 空队列返回 `NULL`，交给框架选 `idleproc`。队列非空时由 `le2proc()` 从队首节点找到 PCB。 |
| `RR_proc_tick` | 时间片为正时减一。耗尽时设置 `need_resched`，trap 返回用户态前由框架触发调度。 |

#### 实现思路

**Lab5 与 Lab6 的 `schedule()`**

Lab5 从当前进程在 `proc_list` 中的位置开始向后扫描，找到第一个 `PROC_RUNNABLE` 进程。Lab6 先把仍可运行的当前进程放回运行队列，再调用 `pick_next()` 和 `dequeue()`，最后由 `proc_run()` 切换。以 RR 为例，时钟耗尽 A 的时间片后，B、C 已在等待时，A 会回到队尾，顺序变为 B、C、A，框架随即取出 B。沿用 Lab5 的扫描逻辑会绕过 RR 队列，唤醒入队的顺序也会失去作用。

**RR 的取舍与拓展**

双向链表让队尾入队、队首选取和出队都为常数时间。持续就绪的进程每轮各得到一次运行机会。同一组时间片下，CPU 密集进程得到近似相同的 CPU 时间。交互进程排在多个 CPU 密集进程之后时，仍要等待它们运行。缩短时间片可以减少一次轮转的等待时间，同时增加上下文切换和缓存重填的开销。拉长时间片可以提高批处理效率，但队尾响应会更慢。

若要让 AI 实现带优先级的 RR，可以要求它在入队时把新时间片按优先级映射到有上下限的长度，保留同一队列内的轮转顺序，并验证低优先级进程仍有进展、较高优先级进程长期得到更多 CPU 时间。当前代码运行在单核的全局 `rq` 上，本地关中断保护队列。改成多核时，提示词需要明确每核的运行队列和当前进程、队列锁及锁顺序、迁移时的进程归属和状态更新、跨核唤醒，以及并发入队与负载均衡测试。

#### 实现迭代过程

##### 第一阶段 · 对齐队列与时间片规格

核对 `schedule()` 的入队、选取、出队顺序后确定链表操作。课程测试会对一个清零的临时队列直接调用 `RR_init()`，于是把默认时间片一并纳入初始化规格，使独立调用和正常启动都能分配 5 个节拍。

##### 第二阶段 · 运行课程检查

原版评分在链接 Stride 测试时找不到当前模板尚未实现的 `stride_sched_class`。在 WSL 临时副本跳过该模块的测试调用与评分项，执行 RR 检查和 `priority` 用例。构建错误及两次评分结果见第五节。

### Challenge 2：CFS 调度算法

**负责人**　2412979-单馨淼

#### 模块功能描述

在 `kern/schedule/default_sched_cfs.c` 实现简化 CFS，提供按进程权重记账、选择下一个进程和时钟抢占三个行为，以独立的 `cfs_sched_class` 接入 uCore。

#### 最终提示词

```text
[PROMPT]
按照经典 CFS 的虚拟运行时间思路，在 uCore Lab6 实现 Challenge 2。

[RELY]
对照 Linux 的 CFS 设计文档和本组的 sched_class、skew_heap、clock 与
priority.c。复用 lab6_priority 作为权重，用 rdtime 取得实际运行时长。

[GUARANTEE]
独立实现 cfs_sched_class。默认构建选择 RR，使用编译宏 LAB6_SCHED_CFS
选择 CFS。复用现有斜堆和 schedule() 的入队、选取、出队流程。

[SPECIFICATION]
为进程记录虚拟运行时间及上次记账时刻，为队列记录单调递增的
min_vruntime。按虚拟运行时间选最小者，空队列返回 NULL。
入队时将进程的虚拟运行时间下限设为 min_vruntime。出队时记录时刻，
时钟节拍和切出之前以实际时间乘基准权重再除以进程权重记账。
使用 64 位整数，正的计时增量至少记一个虚拟单位。
当前进程的虚拟运行时间领先堆顶，且差值达到一个按权重折算的时钟
间隔时，请求重调度。用 QEMU 在 RR 与 CFS 下运行同一个 priority
用例，记录子进程计算次数、调度结果和退出后的内存检查。
```

#### 实现要求说明 specification

| 场景 | 预期行为 |
|------|----------|
| 新进程或睡眠进程入队 | 虚拟运行时间至少取队列的 `cfs_min_vruntime`，随后插入斜堆。 |
| 选择进程 | 返回虚拟运行时间最小的堆顶。空堆返回 `NULL`。 |
| 进程出队并开始运行 | 记录 `rdtime`，清除队列归属。 |
| 时钟节拍或切出进程 | 更新实际运行时间对应的虚拟增量，推进最小虚拟运行时间。 |
| 当前进程领先等待者 | 两者差距达到抢占粒度时设置 `need_resched`。 |

#### 实现思路

经典 CFS 优先运行虚拟运行时间最小的进程。权重越大，相同实际时长增加的虚拟运行时间越少。CFS 用运行队列的最小虚拟运行时间作为新任务的起点，并通过抢占粒度控制切换频率。[Linux 内核文档：CFS Scheduler](https://docs.kernel.org/scheduler/sched-design-CFS.html)

uCore 版复用已有斜堆。等待进程以 `cfs_vruntime` 排序，堆顶是下次调度的候选。记账按 `实际计时增量 × 1024 / lab6_priority` 更新当前进程，堆内等待者的比较键保持稳定。`cfs_min_vruntime` 随当前进程与堆顶进程的较小值单调推进，唤醒后的进程从当前基准参与竞争。抢占粒度用一个时钟间隔按当前权重折算。

#### 实现迭代过程

##### 第一阶段 · 确定记账位置

走查时发现只在时钟节拍结算会漏记两次节拍之间主动让出或阻塞的运行时间。因此在 `schedule()` 增加可选的 `put_prev` 回调，在切出前按实际时长补账。

##### 第二阶段 · 对照权重效果

分别用 RR 与 CFS 构建并运行 `priority`。该程序启动五个持续计算的子进程并设置权重 1 到 5。约两秒后，用 `acc` 和 `sched result` 比较 CPU 分配，并检查进程退出和内存回收。结果见第五节。

---

## 五、测试与验证

### 功能模块一 部分验证

| 检查 | 结果 | 结果范围 |
|------|------|----------|
| 宿主 GCC 语法检查 | 47 个 C 编译单元通过 | 检查 C 源码语法和声明 |
| 调度框架模拟 | 通过 | 使用临时调度类驱动 `sched.c`，覆盖唤醒入队、节拍转发、当前进程重新入队、idle 回退和恢复中断状态 |
| RV64 构建、QEMU 和 `make grade` | 见下节 | RR 与 CFS 已运行；完整评分依赖 Stride |

### 功能模块二与 Challenge 2

在 WSL 中从 `lab6/code` 构建。切换调度类之前先清理目标文件，再重新编译。

```sh
# RR
make clean
make -j4 build-priority
make qemu

# CFS
make clean
make -j4 build-priority DEFS=-DLAB6_SCHED_CFS
make qemu
```

原版 `make grade GDB=gdb-multiarch` 注入测试后，`build-priority` 因当前源码缺少 `stride_sched_class` 定义而无法链接，评分退出码为 2。随后在 WSL 临时副本里跳过 Stride 的测试调用和对应的 10 分评分项，用原有 RR 和其余课程检查重新执行，退出码为 0。以下为两次命令的输出节选。

```text
lab6 injection complete
priority:                gmake build-priority failed
make: *** [Makefile:264: grade] Error 1
复查链接输出：undefined reference to `stride_sched_class`

lab6 injection complete
priority:                (3.4s)
  -check result:                               -RR Scheduler:                             OK
OK
  -check output:                             OK
Total Score: 50/50
```

QEMU 控制台的 `acc` 为计算循环计数，`sched result` 是程序将各计数除以权重 1 的计数后四舍五入得到的整数。

| 子进程权重 | RR `acc` | CFS `acc` |
|------------|-----------|------------|
| 1 | 704000 | 236000 |
| 2 | 664000 | 436000 |
| 3 | 708000 | 640000 |
| 4 | 688000 | 856000 |
| 5 | 660000 | 1068000 |

RR 启动显示 `sched class: RR_scheduler`。五个子进程的计数接近，控制台打印 `sched result: 1 1 1 1 1`。CFS 启动显示 `sched class: cfs_scheduler`。权重越大，计算次数越多，控制台打印 `sched result: 1 2 3 4 5`。两次运行都打印了 `all user-mode processes have quit.` 和 `init check memory pass.`。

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

#### 模块二与 Challenge 2 对应的知识点

| 实验中的内容 | 对应的 OS 原理 |
|--------------|---------------|
| RR 的队尾入队和队首选取 | 时间片轮转。按就绪顺序给进程运行机会，通过时钟抢占限制连续运行时长。 |
| CFS 的权重和虚拟运行时间 | 比例份额。以归一化的运行时间比较服务进度，让持续就绪的进程按权重分享 CPU。 |

优先级反转涉及高优先级进程等待低优先级进程持有的锁。它需要锁等待关系和优先级继承机制，本实验的 `priority` 用例考察同一运行队列中持续就绪进程的 CPU 分配。

### AI 协作开发的经验

提示词按初始化、节拍、进程选择三段写出预期行为，便于逐段核对上一实验的代码和 Lab6 的接口。走查时发现了用户指针宽度和评分提前退出两个移植问题。宿主检查覆盖 C 语法和通用队列路径，实际切换、优先级效果和评分仍需要 QEMU 联调。
