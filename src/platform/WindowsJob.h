#pragma once

#include <QtGlobal>

/** A Windows job object that ends the processes in it when Pierr ends, however it ends (rqbit). */
namespace WindowsJob {
void add(qint64 processId);
}
