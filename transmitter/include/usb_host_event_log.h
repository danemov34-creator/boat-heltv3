#pragma once

class EventLog;

void usbHostEventLogInit(EventLog* log);
void usbHostLogInfo(const char* message);
void usbHostLogWarn(const char* message);
