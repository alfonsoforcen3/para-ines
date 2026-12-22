#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

// Only the Arduino loop submits operations. It keeps servicing the display
// while the other core owns the HTTP client and any staging stream. The loop
// waits for completion before using the result or destroying those objects.
class NetworkWait {
  struct Job {
    void (*invoke)(void *);
    void *context;
  };
  QueueHandle_t jobs = nullptr;
  SemaphoreHandle_t done = nullptr;
  TaskHandle_t worker = nullptr;

  static void dispatch(void *arg) {
    auto &self = *static_cast<NetworkWait *>(arg);
    Job job;
    for (;;) {
      if (xQueueReceive(self.jobs, &job, portMAX_DELAY) == pdTRUE) {
        job.invoke(job.context);
        xSemaphoreGive(self.done);
      }
    }
  }

public:
  void begin() {
    jobs = xQueueCreate(1, sizeof(Job));
    done = xSemaphoreCreateBinary();
    if (jobs && done) xTaskCreatePinnedToCore(dispatch, "relay", 12288, this, 1, &worker, 0);
  }

  template<class Operation>
  void run(Operation operation, void (*service)()) {
    Job job{[](void *ctx) { (*static_cast<Operation *>(ctx))(); }, &operation};
    // Keep the original transport available even under memory pressure.
    if (!worker || xQueueSend(jobs, &job, 0) != pdTRUE) {
      operation();
      return;
    }
    while (xSemaphoreTake(done, pdMS_TO_TICKS(8)) != pdTRUE) service();
  }
};
