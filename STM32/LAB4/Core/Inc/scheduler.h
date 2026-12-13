#ifndef INC_SCHEDULER_H_
#define INC_SCHEDULER_H_

#include <stdint.h>

#define SCH_MAX_TASKS         10
#define SCH_INVALID_TASK_ID   UINT32_MAX

/*
 * Moi delay va period duoc tinh bang tick.
 * Trong project nay: 1 tick = 10 ms.
 */

void SCH_Init(void);

void SCH_Update(void);

void SCH_Dispatch_Tasks(void);

uint32_t SCH_Add_Task(
    void (*pFunction)(void),
    uint32_t delay,
    uint32_t period
);

uint8_t SCH_Delete_Task(uint32_t taskID);

#endif /* INC_SCHEDULER_H_ */
