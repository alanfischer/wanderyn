#include <vrtoad/Engine/vrtoadIncludes.h>
#include "TadpoleEntity.h"
#include "TadpoleFactory.h"

class PlayerSpawn:public TadpoleEntity{
public:
	setClassname(PlayerSpawn,TadpoleEntity);
};

EntityFactory(PlayerSpawn);
EntityNamedFactory(info_player_start,PlayerSpawn);

