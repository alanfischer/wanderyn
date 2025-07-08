#ifndef TADPOLE_SKY_H
#define TADPOLE_SKY_H

#include <vrtoad/Engine/vrtoadIncludes.h>
#include <vrtoad/Engine/Entities/LightEntity.h>
#include <vrtoad/Threads/Threads.h>

using namespace vrtoad;

namespace tadpole{

class Sky{
public:
	class CloudLayer{
	public:
		CloudLayer(){
			startFadeTime=0;
			fadeLength=5;
			density=.5f;
			setColor(1,1,1);
			setWind(0.001f,0.002f);
			movementScale=8000;
		}

		~CloudLayer(){
		}

		void setMovementScale(float m){movementScale=m;}
		void setWind(float x,float y){wind[0]=x;wind[1]=y;}
		void setDensity(float d){density=d;}
		void setFadeLength(float l){fadeLength=l;}
		void setColor(float r,float g,float b){color[0]=r;color[1]=g;color[2]=b;}

		TextureResourcePtr cloudTexture1;
		TextureResourcePtr cloudTexture2;
		float startFadeTime;
		float fadeLength;
		Vector2 wind;
		float density;
		float movementScale;
		Vector4 color;
	};

	Sky(EngineI *engine);
	virtual ~Sky();

	vrtoad::Image *generateClouds(int numOctaves,float cutoff,float exponent);

	void updateClouds(int layer,TextureResourceManagerI *textureManager);
	void render(RendererI *renderer,Frustum *frustum);
	void renderCloudLayer(const Vector2 &offset,CloudLayer *l,RendererI *renderer);
	void update(float time);

	void setSunRiseOffset(float offset);
	void setMoonRiseOffset(float offset);
	void setSunPeriod(float period);
	void setMoonPeriod(float period);
	
	float getSunBrightness(){return sunBrightness;}
	float getMoonBrightness(){return moonBrightness;}
	Vector4 getSkyColor(){return skyColor;}
	void setSkyScale(float s){mSkyScale=s;}

	void setTimeOfDay(float t){timeOfDay=t;}
	float getTimeOfDay(){return timeOfDay;}

	void setNumberOfCloudLayers(int i);
	CloudLayer *getCloudLayer(int i);

	//void configure(PropertySet *set);

	void setSunLight(LightEntity *light){sunLight=light;}
	void setMoonLight(LightEntity *light){moonLight=light;}

protected:
	float getBrightness(float t);
	void renderCelestialBody(RendererI *r,const Matrix3x3 &rotation,float scale);

	class CloudThread:public vrtoad::Runnable{
	public:
		CloudThread(){
			sky=0;
			generatedClouds=new vrtoad::Image(vrtoad::Image::TYPE_RGBA,16,16);
			memset(generatedClouds->data,0,16*16*4);
			generateClouds=true;
		};

		void run();
		void lock(){mutex.lock();}
		void unlock(){mutex.unlock();}
		vrtoad::Mutex mutex;
		vrtoad::Image *generatedClouds;
		Sky *sky;
		CloudLayer *layer;
		bool generateClouds;
		vrtoad::Thread *thread;
	};

	int numCloudLayers;
	CloudLayer *cloudLayers;
	CloudThread *cloudThreads;

	float timeOfDay;
	float sunRiseOffset;
	float moonRiseOffset;
	float sunPeriod;
	float moonPeriod;
	float sunTime;
	float sunBrightness;
	float sunShineBrightness;
	float moonTime;
	float moonBrightness;
	float moonShineBrightness;

	float mSunDiffuse;
	float mSunAmbient;
	float mMoonDiffuse;
	float mMoonAmbient;

	LightEntity *sunLight;
	LightEntity *moonLight;

	Matrix3x3 sunRotate;
	Matrix3x3 moonRotate;
	Vector4 skyColor;
	IndexBufferPtr skyIndexBuffer;
	VertexBufferPtr skyVertexBuffer;

	Matrix3x3 starMatrix[100];
	float starScales[100];

	IndexBufferPtr mSunIndexBuffer;
	VertexBufferPtr mSunVertexBuffer;
	TextureResourcePtr mSunTexture;
	TextureResourcePtr mMoonTexture;
	TextureResourcePtr mStarTexture;

	EngineI *mEngine;

	// Cloud parameters
	unsigned int mNumCloudOctaves;
	float mCloudExponent;
	unsigned int mCloudSize;
	unsigned int mCloudScale;
	Vector4 mGraySky;
	float mStarDistance;
	float mFadeToGrayStartDensity;
	float mSkyScale;
	bool mStopThreads;
	bool mThreadsStopped;
};

}

#endif

