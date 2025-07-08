#ifndef ANIMATIONACTION_H
#define ANIMATIONACTION_H

#include "Action.h"

class AnimationAction:public Action{
public:
	typedef Action Super;

	AnimationAction(SkeletalSystem *system){
		vrError("AnimationAction: Call the SmartPointer constructor");
	}

	AnimationAction(SmartPointer<SkeletalSystem> system){
		mSkeletalSystem=system;
		mLoopAnimations=false;
		mDeactivating=false;
		mAmount=1;
		mTime=0;
		mTimedFunctor=0;
		mTimedFunctorTime=0;
		mFadeIn=true;
		mFadeOut=true;
		mKeepLastKeyframe=false;
	}

	virtual ~AnimationAction(){
		delete mTimedFunctor;
	}

	virtual void destroy(){
		delete this;
	}

	virtual void addAnimation(const String &controllerName,const String &animationName,bool looping,float amount=1.0f){
		Animation anim;
		anim.controllerName=controllerName;
		anim.animationIndex=mSkeletalSystem->getAnimationIndexFromName(animationName);
		anim.looping=looping;
		anim.amount=amount;

		mAnimations.push_back(anim);
	}

	virtual void activate(){
		if(mActive==false){
			Super::activate();

			mTime=0;
			if(mFadeIn){
				mAmount=0;
			}
			else{
				mAmount=1;
			}
			mDeactivating=false;

			playRandomAnimation();
		}
	}

	virtual void update(float dt){
		if(mDeactivating==false){
			Super::update(dt);
		}

		if(mDeactivating==false){
			if(mAmount<1){
				mAmount+=dt*2.0f;
				if(mAmount>1){
					mAmount=1;
				}
			}
		}

		if(dt>0){
			if(mTime<mTimedFunctorTime && mTime+dt>=mTimedFunctorTime){
				if(mTimedFunctor){
					mTimedFunctor->call();
				}
			}
			mTime+=dt;
		}

		bool done=true;
		int i;
		for(i=0;i<mAnimations.size();i++){
			SkeletalController *controller=mSkeletalSystem->getController(mAnimations[i].controllerName);
			if(controller){
				// Set these things even if the animation is no longer 'playing'.  It could be just in the last keyframe
				float amount=mAnimations[i].amount*mAmount;
				controller->setAmount(mAnimations[i].animationIndex,amount);
				if(controller->isAnimationAnimating(mAnimations[i].animationIndex)==true){
					done=false;
				}
			}
		}
		if(done){
			if(mLoopAnimations){
				playRandomAnimation();
			}
			else if(mKeepLastKeyframe==false){
				deactivate();
			}
		}

		if(mDeactivating){
			if(mAmount>0){
				mAmount-=dt*2.0f;
				if(mAmount<0){
					mAmount=0;
				}
			}

			if(mAmount==0){
				int i;
				for(i=0;i<mAnimations.size();i++){
					SkeletalController *controller=mSkeletalSystem->getController(mAnimations[i].controllerName);
					if(controller && controller->isAnimationAnimating(mAnimations[i].animationIndex)){
						controller->stopAnimation(mAnimations[i].animationIndex);
					}
				}

				Super::deactivate();
			}
		}
	}

	virtual void deactivate(){
		if(mFadeOut){
			mDeactivating=true;
		}
		else{
			int i;
			for(i=0;i<mAnimations.size();i++){
				SkeletalController *controller=mSkeletalSystem->getController(mAnimations[i].controllerName);
				if(controller){
					controller->stopAnimation(mAnimations[i].animationIndex);
				}
			}
			Super::deactivate();
		}
	}

	virtual void setLoopAnimations(bool l){
		mLoopAnimations=l;
		setKeepLastKeyframe(l);
	}

	virtual void setTimedFunctor(Functor *f,float time){
		mTimedFunctor=f;
		mTimedFunctorTime=time;
	}

	virtual void setFadeInOut(bool in,bool out){
		mFadeIn=in;
		mFadeOut=out;
	}

	virtual void setKeepLastKeyframe(bool k){
		mKeepLastKeyframe=k;
	}

protected:
	class Animation{
	public:
		Animation(){
			animationIndex=0;
			looping=false;
			amount=1;
		}

		String controllerName;
		int animationIndex;
		bool looping;
		float amount;
	};

	void playRandomAnimation(){
		int i;
		for(i=0;i<mAnimations.size();i++){
			SkeletalController *controller=mSkeletalSystem->getController(mAnimations[i].controllerName);
			if(controller){
				controller->stopAnimation(mAnimations[i].animationIndex);
			}
		}

		i=randomInt(0,mAnimations.size());
		SkeletalController *controller=mSkeletalSystem->getController(mAnimations[i].controllerName);
		if(controller){
			controller->startAnimation(mAnimations[i].animationIndex,mAnimations[i].looping,mAnimations[i].amount*mAmount,true);//mKeepLastKeyframe);
		}

		mTime=0;
	}

	SmartPointer<SkeletalSystem> mSkeletalSystem;
	std::vector<Animation> mAnimations;
	bool mLoopAnimations;
	bool mDeactivating;
	float mAmount;

	float mTime;
	Functor *mTimedFunctor;
	float mTimedFunctorTime;
	bool mFadeIn;
	bool mFadeOut;
	bool mKeepLastKeyframe;
};

#endif

