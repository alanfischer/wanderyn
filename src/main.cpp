#include "WanderynApp.h"

#include <vrj/Kernel/Kernel.h>

int main(int argc, char* argv[]){
	if(argc<=1){
		std::cout << "\n\n";
		std::cout << "Usage: " << argv[0] << " vjconfigfile[0] vjconfigfile[1] ... vjconfigfile[n]" << std::endl;

		return 1;
	}

	vrj::Kernel *kernel=vrj::Kernel::instance();
	vrj::App *application=new WanderynApp(kernel);

	int i;
	for(i=1;i<argc;++i){
		kernel->loadConfigFile(argv[i]);
	}

	kernel->start();

	kernel->setApplication(application);

	kernel->waitForKernelStop();

	delete application;

	return 0;
}
