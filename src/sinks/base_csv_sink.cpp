#include "base_csv_sink.h"

bool BaseCsvSink::begin(SinkContext &ctx) {
  _ctx = ctx;

  return true;
}
