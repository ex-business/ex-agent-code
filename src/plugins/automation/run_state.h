#pragma once
namespace exagent::automation {
// 沿用既有自动化记录的数字契约；Skipped保留忙碌及超期跳过的证据。
enum RunState {
  Created = 0,
  Running = 1,
  Completed = 2,
  Failed = 3,
  Cancelled = 4,
  Interrupted = 5,
  Skipped = 6
};
} // namespace exagent::automation
