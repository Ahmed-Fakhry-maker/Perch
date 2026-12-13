#pragma once
#include "task_time.h"
#include "../domain/task.h"

namespace dayapp {
// Content is independent of the themed native dialog that presents it.
inline std::wstring taskReminderText(const Task& task) {
    return task.title+L"\r\n\r\nTask time: "+formattedTaskTime(task.dueAt)+
        L"\n\nDismiss this reminder with OK. Your task stays unfinished.";
}
}
