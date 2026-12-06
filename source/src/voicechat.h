#ifndef VOICECHAT_H
#define VOICECHAT_H

void voicechat_init();
void voicechat_shutdown();
void voicechat_update();
void voicechat_set_ptt(bool active);
bool voicechat_is_ptt();
bool voicechat_is_initialized();
bool voicechat_is_speaking();
int voicechat_capture_device_count();
const char *voicechat_capture_device_name(int index);
int voicechat_capture_device_selected();
bool voicechat_set_capture_device(int index);
void voicechat_set_test_mode(bool enabled);
bool voicechat_test_mode();
void voicechat_receive(int sender, const uchar *data, int len);
bool voicechat_is_remote_speaking(int cn);
void voicechat_render();

#endif