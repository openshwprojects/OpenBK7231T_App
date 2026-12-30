
void HAL_RebootModule();
void HAL_Delay_us(int delay);
void HAL_Configure_WDT();
void HAL_Run_WDT();
void HAL_RegisterPlatformSpecificCommands();
#if PLATFORM_ECR6600
int HAL_ECR6600_ScheduleDeepSleep(unsigned int sleepSeconds);
#endif
