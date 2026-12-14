// Re-apply project glue after CubeMX regenerates code. Idempotent. Run: node apply-patches.js
const fs = require('fs');
function patch(path, anchor, add, mark) {
  let s = fs.readFileSync(path, 'utf8');
  if (s.includes(mark)) return;
  const nl = s.includes('\r\n') ? '\r\n' : '\n';
  if (!s.includes(anchor)) throw new Error(path + ': anchor missing: ' + anchor);
  s = s.replace(anchor, anchor + nl + add.join(nl));
  fs.writeFileSync(path, s);
}
patch('Core/Src/freertos.c', '/* USER CODE BEGIN Includes */', ['#include "tasks.h"', '#include "trace.h"'], '#include "tasks.h"');
patch('Core/Src/freertos.c', '  /* USER CODE BEGIN RTOS_THREADS */', ['  app_start();'], 'app_start();');
patch('Core/Src/freertos.c', '   functions can be used (those that end in FromISR()). */', ['   trace_tick();'], 'trace_tick();');
patch('Core/Src/freertos.c', '  /* USER CODE BEGIN StartDefaultTask */', ['  osThreadExit();  /* unused: app_start() creates the real tasks */'], 'osThreadExit();');
patch('Core/Inc/FreeRTOSConfig.h', '/* USER CODE BEGIN Includes */', ['#include "trace.h"'], '#include "trace.h"');
patch('Core/Inc/FreeRTOSConfig.h', '/* USER CODE BEGIN Defines */', ['#define traceTASK_SWITCHED_OUT() trace_switch_out()', '#define traceTASK_SWITCHED_IN()  trace_switch_in()'], 'traceTASK_SWITCHED_OUT');
patch('Makefile', 'C_SOURCES =  \\', ['../app/adc_conv.c \\','../app/echo.c \\','../app/frame.c \\','../app/pipeline.c \\','../app/profile.c \\','../app/sample_log.c \\','../app/temp_filter.c \\','../app/threshold.c \\','../drivers/w25q.c \\','../drivers/w25q_hal.c \\','../rtos/app_tasks.c \\','../rtos/trace.c \\'], '../app/adc_conv.c');
patch('Makefile', 'C_INCLUDES =  \\', ['-I../app \\','-I../drivers \\','-I../rtos \\'], '-I../app');
console.log('patched');
