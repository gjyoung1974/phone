#pragma once

void sms_init(void);
int  sms_send(const char *number, const char *text);
void sms_list(void);
void sms_read(int index);
void sms_delete(int index);
