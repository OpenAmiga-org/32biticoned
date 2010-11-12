
#include "env.h"

CEnvironment *SetupEnvironment( void );
void ShutdownEnvironment( CEnvironment *env );

int main()
{
	CEnvironment *env;
	
	if ((env = SetupEnvironment()) != NULL)
	{
		env->HandleInput();
		ShutdownEnvironment( env );
	}
	return 0;
}
