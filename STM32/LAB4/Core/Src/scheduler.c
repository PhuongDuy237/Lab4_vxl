#include "scheduler.h"
#include "main.h"

#define SCH_NO_TASK  (-1)

typedef struct
{
    void (*pTask)(void);

    uint32_t dueTick;      /* Thoi diem task den han */
    uint32_t period;       /* Chu ky lap, tinh bang tick */
    uint32_t taskID;

    int32_t next;

    uint8_t active;        /* Slot dang duoc su dung */
    uint8_t queued;        /* Task dang trong hang doi */
    uint8_t running;       /* Callback dang duoc thuc thi */
} SCH_Task;

static SCH_Task tasks[SCH_MAX_TASKS];

static int32_t queueHead = SCH_NO_TASK;

static volatile uint32_t schedulerTick = 0;

static uint32_t nextTaskID = 0;


/*
 * So sanh hai thoi diem tick.
 *
 * Tra ve 1 neu a den truoc b.
 * Cac thoi diem phai cach nhau duoi 2^31 tick.
 */
static uint8_t SCH_TimeBefore(uint32_t a, uint32_t b)
{
    return ((int32_t)(a - b) < 0);
}


/*
 * Kiem tra task da den han hay chua.
 */
static uint8_t SCH_IsDue(uint32_t now, uint32_t due)
{
    return ((int32_t)(now - due) >= 0);
}


/*
 * Chen task vao hang doi theo thu tu thoi diem den han.
 *
 * Phai goi khi ngat dang bi chan.
 */
static void SCH_InsertTask(int32_t index)
{
    int32_t current = queueHead;
    int32_t previous = SCH_NO_TASK;

    while (
        current != SCH_NO_TASK &&
        !SCH_TimeBefore(tasks[index].dueTick, tasks[current].dueTick)
    )
    {
        previous = current;
        current = tasks[current].next;
    }

    tasks[index].next = current;
    tasks[index].queued = 1;

    if (previous == SCH_NO_TASK)
    {
        queueHead = index;
    }
    else
    {
        tasks[previous].next = index;
    }
}


/*
 * Xoa mot task khoi hang doi.
 *
 * Phai goi khi ngat dang bi chan.
 */
static void SCH_RemoveFromQueue(int32_t index)
{
    int32_t current = queueHead;
    int32_t previous = SCH_NO_TASK;

    while (current != SCH_NO_TASK && current != index)
    {
        previous = current;
        current = tasks[current].next;
    }

    if (current == SCH_NO_TASK)
    {
        return;
    }

    if (previous == SCH_NO_TASK)
    {
        queueHead = tasks[current].next;
    }
    else
    {
        tasks[previous].next = tasks[current].next;
    }

    tasks[current].next = SCH_NO_TASK;
    tasks[current].queued = 0;
}


/*
 * Khoi tao scheduler.
 *
 * Goi truoc khi bat timer va truoc khi them task.
 */
void SCH_Init(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    queueHead = SCH_NO_TASK;
    schedulerTick = 0;
    nextTaskID = 0;

    for (uint32_t i = 0; i < SCH_MAX_TASKS; i++)
    {
        tasks[i].pTask = 0;
        tasks[i].dueTick = 0;
        tasks[i].period = 0;
        tasks[i].taskID = SCH_INVALID_TASK_ID;

        tasks[i].next = SCH_NO_TASK;

        tasks[i].active = 0;
        tasks[i].queued = 0;
        tasks[i].running = 0;
    }

    if (primask == 0)
    {
        __enable_irq();
    }
}


/*
 * Goi moi 10 ms trong ngat TIM2.
 *
 * Khong chay callback trong ngat.
 */
void SCH_Update(void)
{
    schedulerTick++;
}


/*
 * Them task.
 *
 * delay: so tick cho den lan chay dau.
 * period: so tick giua cac lan chay.
 *         period = 0: chi chay mot lan.
 */
uint32_t SCH_Add_Task(
    void (*pFunction)(void),
    uint32_t delay,
    uint32_t period
)
{
    if (pFunction == 0)
    {
        return SCH_INVALID_TASK_ID;
    }

    /*
     * Phep so sanh thoi gian trong code nay chi an toan
     * voi delay va period nho hon 2^31 tick.
     */
    if (delay >= 0x80000000UL || period >= 0x80000000UL)
    {
        return SCH_INVALID_TASK_ID;
    }

    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    int32_t index = SCH_NO_TASK;

    for (int32_t i = 0; i < SCH_MAX_TASKS; i++)
    {
    	if (tasks[i].active == 0 && tasks[i].running == 0)
        {
            index = i;
            break;
        }
    }

    if (index == SCH_NO_TASK)
    {
        if (primask == 0)
        {
            __enable_irq();
        }

        return SCH_INVALID_TASK_ID;
    }

    /*
     * Gia tri UINT32_MAX duoc danh rieng cho ID loi.
     */
    if (nextTaskID == SCH_INVALID_TASK_ID)
    {
        nextTaskID = 0;
    }

    uint32_t newID = nextTaskID++;

    tasks[index].pTask = pFunction;
    tasks[index].dueTick = schedulerTick + delay;
    tasks[index].period = period;
    tasks[index].taskID = newID;

    tasks[index].next = SCH_NO_TASK;
    tasks[index].active = 1;
    tasks[index].queued = 0;
    tasks[index].running = 0;

    SCH_InsertTask(index);

    if (primask == 0)
    {
        __enable_irq();
    }

    return newID;
}


/*
 * Chay cac task da den han.
 *
 * Goi lien tuc trong while(1).
 */
void SCH_Dispatch_Tasks(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    int32_t index = queueHead;

    if (
        index == SCH_NO_TASK ||
        !SCH_IsDue(schedulerTick, tasks[index].dueTick)
    )
    {
        if (primask == 0)
        {
            __enable_irq();
        }

        return;
    }

    /*
     * Lay task dau tien ra khoi hang doi.
     */
    queueHead = tasks[index].next;

    tasks[index].next = SCH_NO_TASK;
    tasks[index].queued = 0;
    tasks[index].running = 1;

    void (*taskFunction)(void) = tasks[index].pTask;
    uint32_t period = tasks[index].period;
    uint32_t previousDueTick = tasks[index].dueTick;

    if (primask == 0)
    {
        __enable_irq();
    }

    /*
     * Chay callback ngoai vung chan ngat.
     */
    taskFunction();

    primask = __get_PRIMASK();
    __disable_irq();

    tasks[index].running = 0;

    /*
     * Neu task da tu xoa trong callback, khong them lai.
     */
    if (tasks[index].active != 0)
    {
        if (period == 0)
        {
            /*
             * Task one-shot: chay xong thi giai phong slot.
             */
            tasks[index].active = 0;
            tasks[index].pTask = 0;
            tasks[index].taskID = SCH_INVALID_TASK_ID;
        }
        else
        {
            /*
             * Chay theo lich cu de han che sai lech chu ky.
             *
             * Neu callback cham, cac lan da qua se duoc
             * dispatch o cac vong while tiep theo.
             */
            tasks[index].dueTick = previousDueTick + period;
            SCH_InsertTask(index);
        }
    }
    else
    {
        /*
         * Task da bi xoa trong khi callback dang chay.
         * Luc nay moi giai phong slot.
         */
        tasks[index].pTask = 0;
        tasks[index].taskID = SCH_INVALID_TASK_ID;
    }

    if (primask == 0)
    {
        __enable_irq();
    }
}


/*
 * Xoa task theo ID.
 *
 * Tra ve 1 neu xoa thanh cong.
 * Tra ve 0 neu khong tim thay ID.
 */
uint8_t SCH_Delete_Task(uint32_t taskID)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    int32_t index = SCH_NO_TASK;

    for (int32_t i = 0; i < SCH_MAX_TASKS; i++)
    {
        if (
            tasks[i].active != 0 &&
            tasks[i].taskID == taskID
        )
        {
            index = i;
            break;
        }
    }

    if (index == SCH_NO_TASK)
    {
        if (primask == 0)
        {
            __enable_irq();
        }

        return 0;
    }

    if (tasks[index].queued != 0)
    {
        SCH_RemoveFromQueue(index);
    }

    tasks[index].active = 0;

    /*
     * Neu callback dang chay, slot se duoc giai phong
     * sau khi callback tra ve.
     */
    if (tasks[index].running == 0)
    {
        tasks[index].pTask = 0;
        tasks[index].taskID = SCH_INVALID_TASK_ID;
    }

    if (primask == 0)
    {
        __enable_irq();
    }

    return 1;
}
