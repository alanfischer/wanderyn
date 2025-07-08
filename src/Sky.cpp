#include "Sky.h"

#include <vrtoad/Utilities/ImageUtilities.h>
#include <vrtoad/Utilities/PerlinNoise.h>

#define THREADED_CLOUDS
#define SKY_SKYSLICES	32

namespace tadpole{

Sky::Sky(EngineI *engine){
	int i;

	mNumCloudOctaves=4;
	mCloudExponent=0.96f;
	mCloudSize=64;
	mCloudScale=5;
	mGraySky=Vector4(.6f,.6f,.6f,1);
	mStarDistance=100;
	mFadeToGrayStartDensity=0.6f;

	mSunDiffuse=1;
	mSunAmbient=.40f;
	mMoonDiffuse=.45f;
	mMoonAmbient=.25f;

	mEngine=engine;

	cloudLayers=0;
	cloudThreads=0;

	timeOfDay=0;
	sunRiseOffset=0;

	skyIndexBuffer=mEngine->getIndexBufferManager()->loadResource(new IndexBuffer());
	skyVertexBuffer=mEngine->getVertexBufferManager()->loadResource(new VertexBuffer());

	skyVertexBuffer->resize(VertexBufferType(VB_VERTEX|VB_TEXCOORD),SKY_SKYSLICES*3);
	skyIndexBuffer->resize(SKY_SKYSLICES*3);

	for(i=0;i<SKY_SKYSLICES;i++){
		float f1=((float)i/(float)SKY_SKYSLICES)*2.0*vrPi;
		float f2=((float)(i+1)/(float)SKY_SKYSLICES)*2.0*vrPi;
		float sf1=sin(f1);
		float sf2=sin(f2);
		float cf1=cos(f1);
		float cf2=cos(f2);

		int i1=i*3+0,i2=i*3+1,i3=i*3+2;

		skyVertexBuffer->texCoord(i1)=Vector2(sf1+.5,cf1+.5);
		skyVertexBuffer->texCoord(i2)=Vector2(sf2+.5,cf2+.5);
		skyVertexBuffer->texCoord(i3)=Vector2(.5,.5);
		skyVertexBuffer->vertex(i1)=Vector3(sf1,cf1,0);
		skyVertexBuffer->vertex(i2)=Vector3(sf2,cf2,0);
		skyVertexBuffer->vertex(i3)=Vector3(0,0,0.5);
		skyIndexBuffer->index(i1)=i1;
		skyIndexBuffer->index(i2)=i2;
		skyIndexBuffer->index(i3)=i3;
	}

	for(i=0;i<100;i++){
		starMatrix[i]=makeMatrix3x3FromX(toRad(180))*makeMatrix3x3FromZ(toRad(randomFloat(0,360)))*makeMatrix3x3FromY(toRad(randomFloat(0,90)))*makeMatrix3x3FromZ(toRad(randomFloat(0,90)));
		starScales[i]=randomFloat(0.1,0.4);
	}

	sunLight=0;

	mSunIndexBuffer=mEngine->getIndexBufferManager()->loadResource(new IndexBuffer());
	mSunVertexBuffer=mEngine->getVertexBufferManager()->loadResource(new VertexBuffer());
	mSunIndexBuffer->resize(4);
	mSunVertexBuffer->resize(VertexBufferType(VB_VERTEX|VB_TEXCOORD),4);

	mSunIndexBuffer->index(0)=0;
	mSunIndexBuffer->index(1)=1;
	mSunIndexBuffer->index(2)=2;
	mSunIndexBuffer->index(3)=3;

	mSunVertexBuffer->vertex(0)=Vector3(1,-1,0);
	mSunVertexBuffer->texCoord(0)=Vector2(1,0);
	mSunVertexBuffer->vertex(1)=Vector3(1,1,0);
	mSunVertexBuffer->texCoord(1)=Vector2(1,1);
	mSunVertexBuffer->vertex(2)=Vector3(-1,1,0);
	mSunVertexBuffer->texCoord(2)=Vector2(0,1);
	mSunVertexBuffer->vertex(3)=Vector3(-1,-1,0);
	mSunVertexBuffer->texCoord(3)=Vector2(0,0);

	// TODO: Use AnimatedTextures for these?
	mSunTexture=mEngine->getTextureResourceManager()->loadResource("data/Sprites/Sun/sun.bmp");
	mMoonTexture=mEngine->getTextureResourceManager()->loadResource("data/Sprites/Moon/moon.bmp");
	mStarTexture=mEngine->getTextureResourceManager()->loadResource("data/Sprites/Stars/star1.bmp");

	// Setup default values
	setNumberOfCloudLayers(1);

	setSunRiseOffset(100);
	setMoonRiseOffset(400);
	setSunPeriod(600);
	setMoonPeriod(600);

	mStopThreads=false;
	mThreadsStopped=false;
}

Sky::~Sky(){
#	ifdef THREADED_CLOUDS
		vrAlert("Sky::~Sky: Stopping threads");
		mStopThreads=true;
		while(mThreadsStopped==false){
			vrtoad::Thread::sleep(.1f);
		}
		vrAlert("Sky::~Sky: Threads stopped");
#	endif
}

void Sky::setSunRiseOffset(float offset){
	sunRiseOffset=offset;
}

void Sky::setMoonRiseOffset(float offset){
	moonRiseOffset=offset;
}

void Sky::setSunPeriod(float period){
	sunPeriod=period;
}

void Sky::setMoonPeriod(float period){
	moonPeriod=period;
}

Image *Sky::generateClouds(int numOctaves,float cutoff,float exponent){
	int i,j;
	Image *output=new Image(Image::TYPE_RGBA,mCloudSize,mCloudSize);
static float x=0;x+=4;
	PerlinNoise::NoiseGenerator<PerlinNoise::Interpolation::cosine,3> noise(0,numOctaves,0.45f,mCloudScale,mCloudSize);

	for(i=0;i<output->width;i++){
		for(j=0;j<output->height;j++){
			unsigned char r,g,b,a;

			r=255;g=255;b=255;

			float f[3];f[0]=float(i);f[1]=float(j);f[2]=float(x);
			a=(unsigned char)((127.0*noise.generateNoise(f))+127.0);

			if(a<cutoff*255)
				a=0;
			else
				a=a-(unsigned char)(cutoff*255);
			a=255-(unsigned char)(pow(exponent,a)*255);

			unsigned char *p=&output->data[i*output->width*4+j*4];
			*p=r;
			*(p+1)=g;
			*(p+2)=b;
			*(p+3)=a;
		}

		if(mStopThreads){
			return output;
		}

		vrtoad::Thread::sleep(0);
	}

	return output;
}

float Sky::getBrightness(float t){
	if(t<.25){
		return sin(t*4*vrPi/2.0);
	}
	else if(t>=.25 && t<.75){
		return 1;
	}
	else{
		return sin((t-.5)*4*vrPi/2.0);
	}
}

void Sky::update(float dt){
	//Clouds
	int i;
	for(i=0;i<numCloudLayers;i++){
		updateClouds(i,mEngine->getTextureResourceManager());
	}

	float dusk=.1f;
	float duskTime;

	//Sun
	if(sunPeriod>0){
		timeOfDay=fmod(mEngine->getTime() + sunRiseOffset,sunPeriod)/sunPeriod;

		sunRotate=makeMatrix3x3FromX(toRad(90))*makeMatrix3x3FromY(timeOfDay*2*vrPi);
		Vector3 sunForward=sunRotate*vrForward;

		if(sunLight){
			sunLight->setDirection(sunForward);
		}
//		sun->setDirection(sunForward);
//		sun2->setDirection(sunForward);
//		sunShineSprite->setDirection(sunForward);

		sunTime=clamp(0,1,timeOfDay*2);

		duskTime=timeOfDay*2+dusk;

		if(duskTime>2){
			duskTime-=2;
		}
		duskTime=duskTime/(1+2*dusk);
		duskTime=clamp(0,1,duskTime);

		sunBrightness=getBrightness(duskTime);
		sunShineBrightness=clamp(0,1,sunBrightness-.4)*4;

		if(sunTime==1){
//			sunLight->setCastsShadows(false);
		}
		else{
//			sunLight->setCastsShadows(true);
		}

		if(sunLight){
			sunLight->setDiffuse(Vector4(sunBrightness,sunBrightness,sunBrightness,1)*mSunDiffuse);
			sunLight->setAmbient(Vector4(sunBrightness,sunBrightness,sunBrightness,1)*mSunAmbient);
		}

//		sun->color=Vector4(sunBrightness*1.5,sunBrightness,sunBrightness,sunBrightness);
//		sun2->color=Vector4(sunShineBrightness,sunShineBrightness,sunShineBrightness,sunShineBrightness);
//		sunShineSprite->color=Vector4(sunShineBrightness,sunShineBrightness,sunShineBrightness,sunShineBrightness);

//		sunFlare->setAlpha(sunShineBrightness);
	}

	//Moon
	if(moonPeriod>0){
		float moonTimeOfDay=fmod(mEngine->getTime() + moonRiseOffset,moonPeriod)/moonPeriod;

		moonRotate=makeMatrix3x3FromX(toRad(90))*makeMatrix3x3FromY(moonTimeOfDay*2*vrPi);
		Vector3 moonForward=moonRotate*vrForward;

		if(moonLight){
			moonLight->setDirection(moonForward);
		}
//		moon->setDirection(moonForward);
//		moonFlare->setDirection(moonForward);

		moonTime=clamp(0,1,moonTimeOfDay*2);

		duskTime=moonTimeOfDay*2+dusk;

		if(duskTime>2){
			duskTime-=2;
		}
		duskTime=duskTime/(1+2*dusk);
		duskTime=clamp(0,1,duskTime);

		moonBrightness=getBrightness(duskTime);
		moonShineBrightness=clamp(0,1,moonBrightness-.5)*1.2;

		if(moonTime==1){
//			moonLight->setCastsShadows(false);
		}
		else{
//			moonLight->setCastsShadows(true);
		}

		if(moonLight){
			moonLight->setDiffuse(Vector4(moonBrightness,moonBrightness,moonBrightness,moonBrightness)*mMoonDiffuse);
			moonLight->setAmbient(Vector4(moonBrightness,moonBrightness,moonBrightness,moonBrightness)*mMoonAmbient);
		}
//		moon->color=Vector4(moonShineBrightness,moonShineBrightness,moonShineBrightness,moonShineBrightness);
//		moonFlare->color=Vector4(moonShineBrightness,moonShineBrightness,moonShineBrightness,moonShineBrightness);

	}

	// Set sky color
	Vector4 blueSky(.47f,.74f,1,1);
	Vector4 redSky(.8f,.5f,0,1);
	redSky=redSky/3;
	Vector4 blackSky;

	float time=clamp(0,1,sunBrightness*1.2);

	float cutoff=.6f;

	if(cloudLayers[0].density>mFadeToGrayStartDensity){
		blueSky=linearInterpolate(blueSky,mGraySky,(cloudLayers[0].density-mFadeToGrayStartDensity)/(1.0-mFadeToGrayStartDensity));
	}

	if(time<cutoff){
		time=(time/cutoff);
		skyColor=linearInterpolate(blackSky,redSky,time);
	}
	else{
		time=(time-cutoff)/(1-cutoff);
		skyColor=linearInterpolate(redSky,blueSky,time);
	}
}

#ifndef THREADED_CLOUDS
void Sky::updateClouds(int layer,TextureResourceManagerI *r){
	CloudLayer *l=&cloudLayers[layer];

	if(l->startFadeTime+l->fadeLength<mEngine->getTime() || l->cloudTexture1==0 || l->cloudTexture2==0){
		Image *clouds=0;
		l->startFadeTime=mEngine->getTime();

		if(l->cloudTexture1==0 || l->cloudTexture2==0){
			clouds=generateClouds(mNumCloudOctaves,1.0-l->density,mCloudExponent);
			l->cloudTexture1=r->loadResource(new TextureResource(clouds));
		}
		else{
			l->cloudTexture1=l->cloudTexture2;
		}

		clouds=generateClouds(mNumCloudOctaves,1.0-l->density,mCloudExponent);
		l->cloudTexture2=r->loadResource(new TextureResource(clouds));
	}
}
#else
void Sky::updateClouds(int layer,TextureResourceManagerI *r){
	CloudLayer *l=&cloudLayers[layer];
	CloudThread *t=&cloudThreads[layer];

	if(l->startFadeTime+l->fadeLength<mEngine->getTime() || l->cloudTexture1==0 || l->cloudTexture2==0){
		Image *clouds=0;

		l->startFadeTime=mEngine->getTime();

		if(l->cloudTexture1==0 || l->cloudTexture2==0){
			clouds=new Image();
			t->lock();
				clouds->copy(t->generatedClouds);
			t->unlock();
			l->cloudTexture1=r->loadResource(new TextureResource(clouds));
		}
		else{
			l->cloudTexture1=l->cloudTexture2;
		}

		clouds=new Image();
		t->lock();
			clouds->copy(t->generatedClouds);
		t->unlock();
		l->cloudTexture2=r->loadResource(new TextureResource(clouds));

		t->generateClouds=true;
	}
}
#endif

void Sky::setNumberOfCloudLayers(int i){
	numCloudLayers=i;

	if(cloudLayers!=0){
		delete[] cloudLayers;
	}
	cloudLayers=new CloudLayer[i];

#ifdef THREADED_CLOUDS
	if(cloudThreads!=0){
		delete[] cloudThreads;
	}
	cloudThreads=new CloudThread[i];

	int j;

	for(j=0;j<i;j++){
		cloudThreads[j].sky=this;
		cloudThreads[j].layer=&cloudLayers[j];
		cloudThreads[j].thread=new vrtoad::Thread(&cloudThreads[j]);
		cloudThreads[j].thread->start();
	}
#endif
}

Sky::CloudLayer *Sky::getCloudLayer(int i){
	if(i>=0 && i<numCloudLayers){
		return &cloudLayers[i];
	}
	else{
		return 0;
	}
}

void Sky::render(RendererI *renderer,Frustum *frustum){
	Vector3 origin=frustum->origin;

	int i=0;
	renderer->setRenderState(FogColorRenderState(skyColor));

	renderer->pushRenderStates();

	renderer->setRenderState(DepthWriteRenderState(false));
	renderer->setRenderState(LightRenderState(false));

	float starBrightness=clamp(0,1,moonBrightness-.4)*1.2;

	renderer->pushMatrix(RendererI::MATRIX_MODELVIEW);
	renderer->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4(origin));
	renderer->pushMatrix(RendererI::MATRIX_MODELVIEW);
	renderer->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4FromScale(Vector3(1,1,1)*mSkyScale));
	Vector2 offset(origin.x,origin.y);
	for(i=0;i<numCloudLayers;i++){
		renderCloudLayer(offset,&cloudLayers[i],renderer);
	}
	renderer->popMatrix(RendererI::MATRIX_MODELVIEW);

	renderer->pushRenderStates();
	renderer->setRenderState(FogRenderState(false));
	renderer->setRenderState(AlphaTestRenderState(false));
	if(sunPeriod>0){
		renderer->setRenderState(BlendRenderState(BlendRenderState::BLEND_ALPHA_ADDITIVE));
		renderer->setRenderState(ColorRenderState(Vector4(sunBrightness*1.5,sunBrightness,sunBrightness,sunBrightness)));
		renderer->setRenderState(TextureRenderState(mSunTexture.get()));
		renderCelestialBody(renderer,makeMatrix3x3FromX(toRad(-90))*sunRotate*makeMatrix3x3FromY(toRad(90)),0.5f);
	}
	if(moonPeriod>0){
		renderer->setRenderState(BlendRenderState(BlendRenderState::BLEND_ALPHA));
		renderer->setRenderState(ColorRenderState(Vector4(1,1,1,1)));
		renderer->setRenderState(TextureRenderState(mMoonTexture.get()));
		renderCelestialBody(renderer,makeMatrix3x3FromX(toRad(-90))*moonRotate*makeMatrix3x3FromY(toRad(90)),0.5f);
	}

	if(starBrightness>.2){
		renderer->setRenderState(BlendRenderState(BlendRenderState::BLEND_COLOR));
		renderer->setRenderState(ColorRenderState(Vector4(1,1,1,1)*(starBrightness)));
		renderer->setRenderState(TextureRenderState(mStarTexture.get()));
		for(i=0;i<100;i++){
			renderCelestialBody(renderer,starMatrix[i],starScales[i]);
		}
	}
	renderer->popRenderStates();

	renderer->popMatrix(RendererI::MATRIX_MODELVIEW);

	renderer->popRenderStates();
}

void Sky::renderCloudLayer(const Vector2 &offset,CloudLayer *l,RendererI *renderer){
	renderer->pushMatrix(RendererI::MATRIX_TEXTURE);

	renderer->multMatrix(RendererI::MATRIX_TEXTURE,makeMatrix4x4(Vector3(l->wind[0]*mEngine->getTime(),l->wind[1]*mEngine->getTime(),0)));
	renderer->multMatrix(RendererI::MATRIX_TEXTURE,makeMatrix4x4(Vector3(offset[0]/(l->movementScale),offset[1]/(l->movementScale),0)));

	renderer->setRenderState(BlendRenderState(BlendRenderState::BLEND_ALPHA));

	float fadeamt=(mEngine->getTime()-l->startFadeTime)/l->fadeLength;
	Vector3 cloudColor=sunBrightness*Vector3(l->color[0],l->color[1],l->color[2]);

	if(l->cloudTexture1!=0){
		renderer->setRenderState(TextureRenderState(l->cloudTexture1.get()));
	}

	renderer->setRenderState(ColorRenderState(Vector4(cloudColor,1-fadeamt)));

	renderer->renderPrimitive(RendererI::PRIMITIVE_TRIS,skyVertexBuffer,skyIndexBuffer);

	if(l->cloudTexture2!=0){
		renderer->setRenderState(TextureRenderState(l->cloudTexture2.get()));
	}

	renderer->setRenderState(ColorRenderState(Vector4(cloudColor,fadeamt)));

	renderer->renderPrimitive(RendererI::PRIMITIVE_TRIS,skyVertexBuffer,skyIndexBuffer);

	renderer->popMatrix(RendererI::MATRIX_TEXTURE);
}

void Sky::renderCelestialBody(RendererI *r,const Matrix3x3 &rotation,float scale){
	r->pushMatrix(RendererI::MATRIX_MODELVIEW);
	r->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4(rotation));
	r->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4(Vector3(0,0,-600)));
	r->multMatrix(RendererI::MATRIX_MODELVIEW,makeMatrix4x4FromScale(Vector3(40,40,40)*scale));
	r->renderPrimitive(RendererI::PRIMITIVE_QUADS,mSunVertexBuffer,mSunIndexBuffer);
	r->popMatrix(RendererI::MATRIX_MODELVIEW);
}

void Sky::CloudThread::run(){
	while(true){
		while(generateClouds==false){
			if(sky->mStopThreads){
				sky->mThreadsStopped=true;
				return;
			}
			vrtoad::Thread::sleep(.1f);
		}
		generateClouds=false;

		Image *clouds=sky->generateClouds(sky->mNumCloudOctaves,1.0-layer->density,sky->mCloudExponent);

		lock();
			delete generatedClouds;
			generatedClouds=clouds;
		unlock();
	}
}
/*
void Sky::configure(PropertySet *set){
	MathPropertySet m(set);

	m.getProperty("NumCloudOctaves",mNumCloudOctaves);
	m.getProperty("CloudExponent",mCloudExponent);
	m.getProperty("CloudSize",mCloudSize);
	m.getProperty("CloudScale",mCloudScale);
	m.getProperty("GraySky",mGraySky);
	m.getProperty("StarDistance",mStarDistance);
	m.getProperty("FadeToGrayStartDensity",mFadeToGrayStartDensity);

	m.getProperty("SunRiseOffset",sunRiseOffset);
	m.getProperty("MoonRiseOffset",moonRiseOffset);
	m.getProperty("SunPeriod",sunPeriod);
	m.getProperty("MoonPeriod",moonPeriod);

	m.getProperty("SunDiffuse",mSunDiffuse);
	m.getProperty("SunAmbient",mSunAmbient);
	m.getProperty("MoonDiffuse",mMoonDiffuse);
	m.getProperty("MoonAmbient",mMoonAmbient);

	if(numCloudLayers>0){
		Vector2 wind(0.001f,0.002f);
		float density(.5);
		float fadeLength(5);
		float movementScale(8000);

		m.getProperty("Wind",wind);
		m.getProperty("Density",density);
		m.getProperty("FadeLength",fadeLength);
		m.getProperty("MovementScale",movementScale);

		cloudLayers[0].setWind(wind.x,wind.y);
		cloudLayers[0].setDensity(density);
		cloudLayers[0].setFadeLength(fadeLength);
		cloudLayers[0].setMovementScale(movementScale);
	}
}
*/
}

