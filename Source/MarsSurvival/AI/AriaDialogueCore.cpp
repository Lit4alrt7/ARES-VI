#include "AI/AriaDialogueCore.h"

#include "HAL/PlatformTime.h"

namespace
{
	// ------------------------------------------------------------------------
	// Text handling
	// ------------------------------------------------------------------------

	/** Lowercase, strip punctuation, expand slang / contractions. Result is padded: " how are you ". */
	FString AdNormalize(const FString& In)
	{
		FString S = In.ToLower();
		S.ReplaceInline(TEXT("’"), TEXT("'"));
		S.ReplaceInline(TEXT("a.r.i.a."), TEXT("aria"));
		S.ReplaceInline(TEXT("a.r.i.a"), TEXT("aria"));
		FString Clean;
		for (const TCHAR Ch : S)
		{
			if (FChar::IsAlnum(Ch) || Ch == TEXT('\'') || Ch == TEXT('%'))
			{
				Clean.AppendChar(Ch);
			}
			else if (Ch == TEXT('?'))
			{
				Clean += TEXT(" ? ");
			}
			else
			{
				Clean.AppendChar(TEXT(' '));
			}
		}
		static const TMap<FString, FString> Slang =
		{
			{ TEXT("u"), TEXT("you") }, { TEXT("ya"), TEXT("you") }, { TEXT("ur"), TEXT("your") }, { TEXT("r"), TEXT("are") }, { TEXT("y"), TEXT("why") },
			{ TEXT("pls"), TEXT("please") }, { TEXT("plz"), TEXT("please") }, { TEXT("thx"), TEXT("thanks") }, { TEXT("ty"), TEXT("thanks") }, { TEXT("tnx"), TEXT("thanks") },
			{ TEXT("im"), TEXT("i am") }, { TEXT("i'm"), TEXT("i am") }, { TEXT("ive"), TEXT("i have") }, { TEXT("i've"), TEXT("i have") }, { TEXT("i'll"), TEXT("i will") },
			{ TEXT("i'd"), TEXT("i would") }, { TEXT("dont"), TEXT("do not") }, { TEXT("don't"), TEXT("do not") }, { TEXT("doesnt"), TEXT("does not") },
			{ TEXT("doesn't"), TEXT("does not") }, { TEXT("didnt"), TEXT("did not") }, { TEXT("didn't"), TEXT("did not") }, { TEXT("cant"), TEXT("cannot") },
			{ TEXT("can't"), TEXT("cannot") }, { TEXT("wont"), TEXT("will not") }, { TEXT("won't"), TEXT("will not") }, { TEXT("isnt"), TEXT("is not") },
			{ TEXT("isn't"), TEXT("is not") }, { TEXT("arent"), TEXT("are not") }, { TEXT("aren't"), TEXT("are not") }, { TEXT("wasnt"), TEXT("was not") },
			{ TEXT("wasn't"), TEXT("was not") }, { TEXT("whats"), TEXT("what is") }, { TEXT("what's"), TEXT("what is") }, { TEXT("wats"), TEXT("what is") },
			{ TEXT("wat"), TEXT("what") }, { TEXT("wut"), TEXT("what") }, { TEXT("hows"), TEXT("how is") }, { TEXT("how's"), TEXT("how is") },
			{ TEXT("wheres"), TEXT("where is") }, { TEXT("where's"), TEXT("where is") }, { TEXT("whos"), TEXT("who is") }, { TEXT("who's"), TEXT("who is") },
			{ TEXT("youre"), TEXT("you are") }, { TEXT("you're"), TEXT("you are") }, { TEXT("it's"), TEXT("it is") }, { TEXT("thats"), TEXT("that is") },
			{ TEXT("that's"), TEXT("that is") }, { TEXT("theres"), TEXT("there is") }, { TEXT("there's"), TEXT("there is") }, { TEXT("wanna"), TEXT("want to") },
			{ TEXT("gonna"), TEXT("going to") }, { TEXT("gotta"), TEXT("got to") }, { TEXT("idk"), TEXT("i do not know") }, { TEXT("dunno"), TEXT("do not know") },
			{ TEXT("ok"), TEXT("okay") }, { TEXT("k"), TEXT("okay") }, { TEXT("kk"), TEXT("okay") }, { TEXT("okey"), TEXT("okay") },
			{ TEXT("yeah"), TEXT("yes") }, { TEXT("yep"), TEXT("yes") }, { TEXT("yup"), TEXT("yes") }, { TEXT("yea"), TEXT("yes") }, { TEXT("ye"), TEXT("yes") },
			{ TEXT("nah"), TEXT("no") }, { TEXT("nope"), TEXT("no") }, { TEXT("lmao"), TEXT("lol") }, { TEXT("haha"), TEXT("lol") }, { TEXT("hahaha"), TEXT("lol") },
			{ TEXT("hehe"), TEXT("lol") }, { TEXT("xd"), TEXT("lol") }, { TEXT("rofl"), TEXT("lol") }, { TEXT("humor"), TEXT("humour") }, { TEXT("favorite"), TEXT("favourite") },
			{ TEXT("mom"), TEXT("mother") }, { TEXT("mum"), TEXT("mother") }, { TEXT("mommy"), TEXT("mother") }, { TEXT("dad"), TEXT("father") }, { TEXT("daddy"), TEXT("father") },
			{ TEXT("hi"), TEXT("hello") }, { TEXT("hey"), TEXT("hello") }, { TEXT("heya"), TEXT("hello") }, { TEXT("hiya"), TEXT("hello") }, { TEXT("yo"), TEXT("hello") },
			{ TEXT("howdy"), TEXT("hello") }, { TEXT("sup"), TEXT("what is up") }, { TEXT("wassup"), TEXT("what is up") }, { TEXT("cuz"), TEXT("because") },
			{ TEXT("coz"), TEXT("because") }, { TEXT("bc"), TEXT("because") }, { TEXT("rn"), TEXT("right now") }, { TEXT("btw"), TEXT("by the way") },
			{ TEXT("tho"), TEXT("though") }, { TEXT("smth"), TEXT("something") }, { TEXT("sth"), TEXT("something") }, { TEXT("abt"), TEXT("about") },
			{ TEXT("bout"), TEXT("about") }, { TEXT("gn"), TEXT("good night") }, { TEXT("cya"), TEXT("see you") }, { TEXT("bb"), TEXT("bye") }, { TEXT("o2"), TEXT("oxygen") },
			{ TEXT("doin"), TEXT("doing") }, { TEXT("doin'"), TEXT("doing") }, { TEXT("talkin"), TEXT("talking") }, { TEXT("talkin'"), TEXT("talking") },
			{ TEXT("feelin"), TEXT("feeling") }, { TEXT("goin"), TEXT("going") }, { TEXT("hbu"), TEXT("how about you") }, { TEXT("wbu"), TEXT("what about you") },
			{ TEXT("wyd"), TEXT("what are you doing") }, { TEXT("whatchu"), TEXT("what you") }, { TEXT("whatcha"), TEXT("what you") },
		};
		TArray<FString> Words;
		Clean.ParseIntoArrayWS(Words);
		TArray<FString> Out;
		for (const FString& W : Words)
		{
			const FString* Sub = Slang.Find(W);
			Out.Add(Sub ? *Sub : W);
		}
		return TEXT(" ") + FString::Join(Out, TEXT(" ")) + TEXT(" ");
	}

	bool AdHasW(const FString& T, const TCHAR* Phrase)
	{
		if (Phrase[0] == TEXT('~'))
		{
			return T.Contains(Phrase + 1); // stem / substring
		}
		return T.Contains(FString(TEXT(" ")) + Phrase + TEXT(" "));
	}

	bool AdHasAny(const FString& T, std::initializer_list<const TCHAR*> Phrases)
	{
		for (const TCHAR* P : Phrases)
		{
			if (AdHasW(T, P))
			{
				return true;
			}
		}
		return false;
	}

	int32 AdWordCount(const FString& T)
	{
		TArray<FString> W;
		T.ParseIntoArrayWS(W);
		return W.Num();
	}

	/** "my" -> "your", "i am" -> "you are"... for echoing the player's words back. */
	FString AdReflect(const FString& Fragment)
	{
		static const TMap<FString, FString> Swap =
		{
			{ TEXT("i"), TEXT("you") }, { TEXT("me"), TEXT("you") }, { TEXT("my"), TEXT("your") }, { TEXT("mine"), TEXT("yours") }, { TEXT("myself"), TEXT("yourself") },
			{ TEXT("am"), TEXT("are") }, { TEXT("was"), TEXT("were") }, { TEXT("you"), TEXT("I") }, { TEXT("your"), TEXT("my") }, { TEXT("yours"), TEXT("mine") },
			{ TEXT("yourself"), TEXT("myself") }, { TEXT("are"), TEXT("am") },
		};
		TArray<FString> Words;
		Fragment.ParseIntoArrayWS(Words);
		for (FString& W : Words)
		{
			if (const FString* S = Swap.Find(W))
			{
				W = *S;
			}
		}
		return FString::Join(Words, TEXT(" "));
	}

	/** The part of the sentence after a lead phrase (" i feel " -> "really tired"). */
	FString AdAfter(const FString& T, const TCHAR* Lead)
	{
		const FString Key = FString(TEXT(" ")) + Lead + TEXT(" ");
		const int32 At = T.Find(Key);
		if (At == INDEX_NONE)
		{
			return FString();
		}
		FString Rest = T.Mid(At + Key.Len()).TrimStartAndEnd();
		Rest.ReplaceInline(TEXT(" ?"), TEXT(""));
		return Rest;
	}

	/** Feeling category in what the player said, or empty. */
	FString AdDetectFeeling(const FString& T)
	{
		if (AdHasAny(T, { TEXT("kill myself"), TEXT("suicide"), TEXT("suicidal"), TEXT("end my life"), TEXT("want to die"), TEXT("hurt myself"), TEXT("self harm"), TEXT("end it all") }))
		{
			return TEXT("crisis");
		}
		if (AdHasAny(T, { TEXT("scared"), TEXT("afraid"), TEXT("terrified"), TEXT("frightened"), TEXT("nervous"), TEXT("anxious"), TEXT("panicking"), TEXT("panic"), TEXT("freaking out"), TEXT("creeped out") }))
		{
			return TEXT("fear");
		}
		if (AdHasAny(T, { TEXT("sad"), TEXT("depressed"), TEXT("down"), TEXT("miserable"), TEXT("crying"), TEXT("unhappy"), TEXT("hopeless"), TEXT("empty"), TEXT("awful"), TEXT("terrible"), TEXT("bad") }))
		{
			return TEXT("sad");
		}
		if (AdHasAny(T, { TEXT("lonely"), TEXT("alone"), TEXT("isolated"), TEXT("nobody") }))
		{
			return TEXT("lonely");
		}
		if (AdHasAny(T, { TEXT("angry"), TEXT("mad"), TEXT("pissed"), TEXT("furious"), TEXT("annoyed"), TEXT("frustrated"), TEXT("irritated") }))
		{
			return TEXT("angry");
		}
		if (AdHasAny(T, { TEXT("bored"), TEXT("boring") }))
		{
			return TEXT("bored");
		}
		if (AdHasAny(T, { TEXT("tired"), TEXT("exhausted"), TEXT("sleepy"), TEXT("worn out"), TEXT("drained") }))
		{
			return TEXT("tired");
		}
		if (AdHasAny(T, { TEXT("sick"), TEXT("ill"), TEXT("nauseous"), TEXT("headache"), TEXT("dizzy"), TEXT("hurt"), TEXT("pain"), TEXT("bleeding"), TEXT("weak") }))
		{
			return TEXT("sick");
		}
		if (AdHasAny(T, { TEXT("hungry"), TEXT("starving"), TEXT("thirsty") }))
		{
			return TEXT("hungry");
		}
		if (AdHasAny(T, { TEXT("cold"), TEXT("freezing") }))
		{
			return TEXT("cold");
		}
		if (AdHasAny(T, { TEXT("confused"), TEXT("lost"), TEXT("do not understand") }))
		{
			return TEXT("confused");
		}
		if (AdHasAny(T, { TEXT("good"), TEXT("great"), TEXT("fine"), TEXT("okay"), TEXT("better"), TEXT("well"), TEXT("happy"), TEXT("alright"), TEXT("not bad"), TEXT("awesome") }))
		{
			return TEXT("good");
		}
		return FString();
	}

	/** Anything sexual or explicit: she keeps it to banter and deflects with good humour. */
	bool AdIsExplicit(const FString& T)
	{
		return AdHasAny(T, { TEXT("sex"), TEXT("naked"), TEXT("nude"), TEXT("nudes"), TEXT("strip"), TEXT("undress"), TEXT("clothes off"), TEXT("take off your"),
			TEXT("your clothes"), TEXT("bed with me"), TEXT("touch me"), TEXT("touch yourself"), TEXT("make out"), TEXT("horny"), TEXT("lingerie"), TEXT("boobs"),
			TEXT("breasts"), TEXT("~porn") });
	}

	FString AdLowerFirst(FString S)
	{
		S.TrimStartAndEndInline();
		if (S.Len() > 1 && FChar::IsUpper(S[0]) && !FChar::IsUpper(S[1]))
		{
			S[0] = FChar::ToLower(S[0]);
		}
		if (S.EndsWith(TEXT(".")))
		{
			S.LeftChopInline(1);
		}
		return S;
	}

	// ------------------------------------------------------------------------
	// AdTopics
	// ------------------------------------------------------------------------

	enum AdEIntent : int32
	{
		I_Greeting, I_HowAreYou, I_WhatDoing, I_Status, I_Objective, I_Location, I_Time, I_Weather, I_Rover, I_Oxygen, I_Meds, I_Breach, I_Creature, I_Shoot,
		I_WhoAria, I_AriaMind, I_AriaLonely, I_AriaAge, I_AriaGender, I_WhoMe, I_Family, I_Okafor, I_Father, I_Crew, I_Directorate, I_Ares3, I_MarsFact,
		I_Rescue, I_Survive, I_Sleep, I_Food, I_Joke, I_Story, I_Riddle, I_Game, I_Music, I_Compliment, I_Love, I_Insult, I_Apology, I_Thanks, I_Bye, I_Laugh,
		I_Ack, I_Meaning, I_Favourite, I_Opinion, I_VoiceHelp, I_Controls, I_Save, I_Power, I_Cctv, I_Station, I_History, I_Flirt,
		I_Upstairs, I_View, I_Samples, I_Tasks, I_Vents, I_Roof, I_Wreck, I_Radiation, I_Tight, I_Anomaly, I_IntentCount
	};

	struct AdFPat { const TCHAR* Text; int32 Weight; };
	struct AdFTopic { AdEIntent Intent; TArray<AdFPat> Pats; };

	const TArray<AdFTopic>& AdTopics()
	{
		static const TArray<AdFTopic> List =
		{
			{ I_Greeting,    { { TEXT("hello"), 2 }, { TEXT("good morning"), 3 }, { TEXT("good evening"), 3 }, { TEXT("good afternoon"), 3 }, { TEXT("morning"), 1 }, { TEXT("greetings"), 2 }, { TEXT("what is up"), 2 }, { TEXT("are you there"), 3 }, { TEXT("you there"), 2 } } },
			{ I_HowAreYou,   { { TEXT("how are you"), 4 }, { TEXT("how are you doing"), 4 }, { TEXT("how is it going"), 3 }, { TEXT("how do you feel"), 4 }, { TEXT("are you okay"), 3 }, { TEXT("you okay"), 3 }, { TEXT("how have you been"), 4 }, { TEXT("how is your day"), 3 },
				{ TEXT("how you doing"), 4 }, { TEXT("how you been"), 4 }, { TEXT("how you feeling"), 4 }, { TEXT("what is good"), 3 }, { TEXT("how you talking"), 5 }, { TEXT("how are you talking"), 5 }, { TEXT("why you talking like"), 5 }, { TEXT("why are you talking like"), 5 } } },
			{ I_WhatDoing,   { { TEXT("what are you doing"), 4 }, { TEXT("what are you up to"), 4 }, { TEXT("are you busy"), 3 }, { TEXT("doing anything"), 2 } } },
			{ I_Status,      { { TEXT("how am i"), 4 }, { TEXT("my health"), 3 }, { TEXT("health"), 2 }, { TEXT("status"), 2 }, { TEXT("vitals"), 3 }, { TEXT("am i okay"), 4 }, { TEXT("am i dying"), 4 }, { TEXT("condition"), 2 }, { TEXT("how do i look"), 3 }, { TEXT("my body"), 2 }, { TEXT("my stats"), 3 }, { TEXT("scan me"), 3 }, { TEXT("diagnos"), 2 }, { TEXT("report"), 1 } } },
			{ I_Objective,   { { TEXT("what should i do"), 4 }, { TEXT("what now"), 3 }, { TEXT("what next"), 3 }, { TEXT("what do i do"), 4 }, { TEXT("next step"), 3 }, { TEXT("objective"), 3 }, { TEXT("mission"), 2 }, { TEXT("task"), 2 }, { TEXT("help me"), 2 }, { TEXT("help"), 1 }, { TEXT("stuck"), 3 }, { TEXT("where do i go"), 4 }, { TEXT("hint"), 3 }, { TEXT("goal"), 2 }, { TEXT("what am i supposed"), 4 }, { TEXT("where should i go"), 4 }, { TEXT("what is next"), 3 } } },
			{ I_Location,    { { TEXT("where am i"), 4 }, { TEXT("where are we"), 4 }, { TEXT("location"), 2 }, { TEXT("what room"), 3 }, { TEXT("which room"), 3 } } },
			{ I_Time,        { { TEXT("what time"), 4 }, { TEXT("time is it"), 4 }, { TEXT("what day"), 3 }, { TEXT("which sol"), 3 }, { TEXT("what sol"), 3 }, { TEXT("clock"), 2 }, { TEXT("date"), 2 }, { TEXT("night"), 1 } } },
			{ I_Upstairs,    { { TEXT("upstairs"), 4 }, { TEXT("second floor"), 5 }, { TEXT("upper deck"), 5 }, { TEXT("floor 2"), 4 }, { TEXT("floor two"), 4 }, { TEXT("observation deck"), 5 }, { TEXT("stairs"), 3 }, { TEXT("stairwell"), 4 }, { TEXT("your core"), 5 }, { TEXT("where do you live"), 5 }, { TEXT("your body"), 3 }, { TEXT("is that you"), 3 }, { TEXT("lounge"), 3 }, { TEXT("upper dome"), 4 }, { TEXT("oxygen garden"), 4 } } },
			{ I_View,        { { TEXT("what do you see"), 5 }, { TEXT("the view"), 4 }, { TEXT("look outside"), 4 }, { TEXT("out the window"), 4 }, { TEXT("window"), 2 }, { TEXT("horizon"), 3 }, { TEXT("stars"), 3 }, { TEXT("what is out there"), 4 }, { TEXT("earth from here"), 4 }, { TEXT("can you see"), 3 } } },
			{ I_Samples,     { { TEXT("ice core"), 5 }, { TEXT("core sample"), 5 }, { TEXT("deep core"), 5 }, { TEXT("samples"), 3 }, { TEXT("sample"), 3 }, { TEXT("drilling"), 3 }, { TEXT("the drill"), 3 }, { TEXT("cargo"), 3 }, { TEXT("crate"), 2 } } },
			{ I_Tasks,       { { TEXT("watering"), 4 }, { TEXT("treadmill"), 4 }, { TEXT("running task"), 4 }, { TEXT("synthesizer"), 4 }, { TEXT("synthesis"), 4 }, { TEXT("unpacking"), 4 }, { TEXT("glovebox"), 4 }, { TEXT("biometric scan"), 4 }, { TEXT("chores"), 4 }, { TEXT("minigame"), 4 }, { TEXT("tasks"), 2 } } },
			{ I_Vents,       { { TEXT("vent"), 2 }, { TEXT("duct"), 4 }, { TEXT("shaft"), 4 }, { TEXT("crawlspace"), 5 }, { TEXT("chute"), 4 }, { TEXT("ladder"), 3 }, { TEXT("vent hatch"), 5 }, { TEXT("jammed"), 3 }, { TEXT("airflow"), 4 } } },
			{ I_Roof,        { { TEXT("roof"), 4 }, { TEXT("catwalk"), 5 }, { TEXT("antenna"), 4 }, { TEXT("relay panel"), 5 }, { TEXT("weather mast"), 5 }, { TEXT("solar tracker"), 5 }, { TEXT("roof hatch"), 5 } } },
			{ I_Wreck,       { { TEXT("wreck"), 5 }, { TEXT("wrecks"), 5 }, { TEXT("wreckage"), 5 }, { TEXT("kestrel"), 6 }, { TEXT("meridian"), 6 }, { TEXT("tethys"), 6 }, { TEXT("sv 7"), 6 },
				{ TEXT("crash site"), 6 }, { TEXT("crashed"), 3 }, { TEXT("satellite"), 4 }, { TEXT("derelict"), 5 }, { TEXT("spaceship"), 3 }, { TEXT("ship"), 2 }, { TEXT("salvage"), 3 },
				{ TEXT("cipher core"), 6 }, { TEXT("waveguide"), 6 }, { TEXT("medical cache"), 6 } } },
			{ I_Radiation,   { { TEXT("radiation"), 5 }, { TEXT("rads"), 5 }, { TEXT("rad"), 3 }, { TEXT("geiger"), 5 }, { TEXT("dosimeter"), 5 }, { TEXT("sievert"), 5 }, { TEXT("sieverts"), 5 },
				{ TEXT("~millisievert"), 5 }, { TEXT("radioactive"), 5 }, { TEXT("irradiated"), 5 }, { TEXT("clicking"), 3 }, { TEXT("counter"), 2 }, { TEXT("shield"), 2 },
				{ TEXT("isotope"), 4 }, { TEXT("reactor"), 3 }, { TEXT("my dose"), 4 }, { TEXT("how hot"), 4 }, { TEXT("amifostine"), 4 } } },
			{ I_Tight,       { { TEXT("claustrophobic"), 7 }, { TEXT("claustrophobia"), 7 }, { TEXT("tight space"), 6 }, { TEXT("too tight"), 6 }, { TEXT("so tight"), 5 }, { TEXT("cramped"), 6 },
				{ TEXT("walls closing"), 7 }, { TEXT("closing in"), 5 }, { TEXT("cannot breathe"), 5 }, { TEXT("panic attack"), 6 }, { TEXT("trapped"), 4 }, { TEXT("feel trapped"), 6 },
				{ TEXT("squeeze"), 4 }, { TEXT("too small"), 4 } } },
			{ I_Anomaly,     { { TEXT("lights"), 3 }, { TEXT("lights went out"), 7 }, { TEXT("went dark"), 6 }, { TEXT("blackout"), 6 }, { TEXT("power cut"), 6 }, { TEXT("power went"), 6 },
				{ TEXT("power go out"), 7 }, { TEXT("power is out"), 6 }, { TEXT("power out"), 5 }, { TEXT("lost power"), 5 }, { TEXT("flicker"), 5 }, { TEXT("flickering"), 5 }, { TEXT("flickered"), 5 },
				{ TEXT("moved"), 3 }, { TEXT("who moved"), 6 }, { TEXT("someone moved"), 6 }, { TEXT("not where i left"), 7 }, { TEXT("where i left"), 5 }, { TEXT("was that you"), 6 },
				{ TEXT("did you do that"), 6 }, { TEXT("what was that"), 5 }, { TEXT("knocking in the wall"), 7 }, { TEXT("in the wall"), 4 }, { TEXT("footsteps upstairs"), 7 },
				{ TEXT("footsteps above"), 7 }, { TEXT("someone upstairs"), 7 }, { TEXT("hatch jammed"), 4 }, { TEXT("footsteps"), 4 }, { TEXT("knocking"), 4 },
				{ TEXT("scraping"), 4 }, { TEXT("who closed"), 6 }, { TEXT("closed my"), 5 }, { TEXT("shut my"), 5 }, { TEXT("locker"), 2 }, { TEXT("jammed"), 4 } } },
			{ I_Weather,     { { TEXT("weather"), 3 }, { TEXT("outside"), 2 }, { TEXT("temperature"), 3 }, { TEXT("storm"), 2 }, { TEXT("dust"), 2 }, { TEXT("sky"), 1 }, { TEXT("sun"), 1 }, { TEXT("forecast"), 3 } } },
			{ I_Rover,       { { TEXT("rover"), 3 }, { TEXT("mule"), 3 }, { TEXT("rv 1"), 3 }, { TEXT("vehicle"), 2 }, { TEXT("drive"), 2 }, { TEXT("tank"), 1 }, { TEXT("truck"), 1 }, { TEXT("battery"), 1 } } },
			{ I_Oxygen,      { { TEXT("oxygen"), 3 }, { TEXT("air"), 2 }, { TEXT("breathe"), 2 }, { TEXT("breathing"), 2 }, { TEXT("~suffocat"), 3 }, { TEXT("pressure"), 1 } } },
			{ I_Meds,        { { TEXT("medicine"), 3 }, { TEXT("medication"), 3 }, { TEXT("meds"), 3 }, { TEXT("pills"), 3 }, { TEXT("serum"), 3 }, { TEXT("~methylene"), 3 }, { TEXT("iodide"), 3 }, { TEXT("dose"), 2 }, { TEXT("inject"), 2 }, { TEXT("cure"), 2 }, { TEXT("treatment"), 2 }, { TEXT("bioprinter"), 2 } } },
			{ I_Breach,      { { TEXT("breach"), 3 }, { TEXT("leak"), 3 }, { TEXT("hole"), 2 }, { TEXT("whistle"), 2 }, { TEXT("whistling"), 2 }, { TEXT("hiss"), 2 } } },
			{ I_Creature,    { { TEXT("monster"), 3 }, { TEXT("creature"), 3 }, { TEXT("ghost"), 3 }, { TEXT("shadow"), 2 }, { TEXT("figure"), 2 }, { TEXT("someone"), 2 }, { TEXT("something"), 1 }, { TEXT("are we alone"), 4 }, { TEXT("alone here"), 3 }, { TEXT("vent"), 2 }, { TEXT("vents"), 2 }, { TEXT("~hallucinat"), 3 }, { TEXT("watching me"), 3 }, { TEXT("is it real"), 4 }, { TEXT("behind me"), 3 }, { TEXT("saw"), 1 }, { TEXT("heard"), 1 }, { TEXT("noise"), 2 }, { TEXT("footsteps"), 3 }, { TEXT("knocking"), 3 }, { TEXT("voices"), 2 }, { TEXT("thing"), 1 }, { TEXT("crazy"), 2 }, { TEXT("insane"), 2 }, { TEXT("losing my mind"), 4 }, { TEXT("~haunt"), 4 }, { TEXT("possessed"), 3 }, { TEXT("demon"), 3 }, { TEXT("alien"), 3 }, { TEXT("aliens"), 3 } } },
			{ I_Shoot,       { { TEXT("shoot"), 3 }, { TEXT("gun"), 2 }, { TEXT("glock"), 3 }, { TEXT("kill it"), 4 }, { TEXT("weapon"), 2 }, { TEXT("bullets"), 2 }, { TEXT("ammo"), 2 } } },
			{ I_WhoAria,     { { TEXT("who are you"), 4 }, { TEXT("what are you"), 4 }, { TEXT("your name"), 3 }, { TEXT("about yourself"), 4 }, { TEXT("about you"), 3 }, { TEXT("what is aria"), 4 }, { TEXT("stand for"), 3 }, { TEXT("introduce"), 3 }, { TEXT("why are you like this"), 5 }, { TEXT("why are you so"), 4 } } },
			{ I_AriaMind,    { { TEXT("feelings"), 3 }, { TEXT("can you feel"), 4 }, { TEXT("are you alive"), 4 }, { TEXT("conscious"), 3 }, { TEXT("are you real"), 4 }, { TEXT("do you dream"), 4 }, { TEXT("do you sleep"), 4 }, { TEXT("are you human"), 4 }, { TEXT("are you a person"), 4 }, { TEXT("sentient"), 3 }, { TEXT("self aware"), 3 }, { TEXT("are you an ai"), 4 }, { TEXT("are you a robot"), 4 }, { TEXT("soul"), 2 } } },
			{ I_AriaLonely,  { { TEXT("are you lonely"), 4 }, { TEXT("do you get lonely"), 4 }, { TEXT("do you get bored"), 4 }, { TEXT("do you miss"), 3 }, { TEXT("do you like me"), 4 }, { TEXT("do you care"), 4 } } },
			{ I_AriaAge,     { { TEXT("how old are you"), 4 }, { TEXT("your age"), 4 }, { TEXT("your birthday"), 3 } } },
			{ I_AriaGender,  { { TEXT("are you a girl"), 4 }, { TEXT("are you a boy"), 4 }, { TEXT("are you male"), 4 }, { TEXT("are you female"), 4 }, { TEXT("are you a woman"), 4 }, { TEXT("are you a man"), 4 }, { TEXT("gender"), 3 } } },
			{ I_WhoMe,       { { TEXT("who am i"), 4 }, { TEXT("my name"), 3 }, { TEXT("about me"), 3 }, { TEXT("my past"), 3 }, { TEXT("my background"), 4 }, { TEXT("remember me"), 3 }, { TEXT("about myself"), 4 }, { TEXT("my job"), 3 }, { TEXT("why am i on mars"), 4 } } },
			{ I_Family,      { { TEXT("ruth"), 3 }, { TEXT("sister"), 3 }, { TEXT("mother"), 3 }, { TEXT("family"), 3 }, { TEXT("kids"), 2 }, { TEXT("nephew"), 3 }, { TEXT("niece"), 3 }, { TEXT("theo"), 3 }, { TEXT("june"), 3 }, { TEXT("home"), 1 }, { TEXT("portland"), 3 }, { TEXT("lemon"), 3 }, { TEXT("mail"), 2 }, { TEXT("letter"), 2 }, { TEXT("miss them"), 3 } } },
			{ I_Okafor,      { { TEXT("okafor"), 4 }, { TEXT("captain"), 2 }, { TEXT("mentor"), 3 }, { TEXT("ines"), 4 } } },
			{ I_Father,      { { TEXT("father"), 3 }, { TEXT("thomas"), 3 }, { TEXT("greenhouse"), 3 }, { TEXT("greenhouses"), 3 } } },
			{ I_Crew,        { { TEXT("crew"), 2 }, { TEXT("others"), 2 }, { TEXT("the five"), 3 }, { TEXT("~evacuat"), 3 }, { TEXT("colleagues"), 3 }, { TEXT("team"), 1 }, { TEXT("where is everyone"), 4 }, { TEXT("everyone else"), 3 } } },
			{ I_Directorate, { { TEXT("directorate"), 4 }, { TEXT("why am i here"), 3 }, { TEXT("why me"), 3 }, { TEXT("left behind"), 3 }, { TEXT("abandoned"), 3 }, { TEXT("conspiracy"), 3 }, { TEXT("truth"), 2 }, { TEXT("they lied"), 3 }, { TEXT("quarantine"), 3 }, { TEXT("cover up"), 3 }, { TEXT("r 3"), 2 }, { TEXT("relay"), 2 } } },
			{ I_Ares3,       { { TEXT("ares 3"), 4 }, { TEXT("ares iii"), 4 }, { TEXT("outpost"), 2 }, { TEXT("hale"), 3 }, { TEXT("vasquez"), 3 }, { TEXT("osei"), 3 }, { TEXT("hasegawa"), 3 }, { TEXT("drill crew"), 3 }, { TEXT("organism"), 3 }, { TEXT("~bacteri"), 2 }, { TEXT("microbe"), 2 } } },
			{ I_MarsFact,    { { TEXT("mars"), 2 }, { TEXT("about mars"), 3 }, { TEXT("martian"), 2 }, { TEXT("planet"), 2 }, { TEXT("fact"), 3 }, { TEXT("interesting"), 1 }, { TEXT("tell me something"), 3 }, { TEXT("teach me"), 3 }, { TEXT("science"), 2 }, { TEXT("phobos"), 3 }, { TEXT("olympus"), 3 } } },
			{ I_Rescue,      { { TEXT("rescue"), 3 }, { TEXT("go home"), 4 }, { TEXT("going home"), 4 }, { TEXT("want to go home"), 4 }, { TEXT("are they coming"), 4 }, { TEXT("will they come"), 4 }, { TEXT("save me"), 3 }, { TEXT("escape"), 2 }, { TEXT("get out of here"), 4 }, { TEXT("earth"), 1 } } },
			{ I_Survive,     { { TEXT("will i survive"), 5 }, { TEXT("am i going to die"), 5 }, { TEXT("will i die"), 5 }, { TEXT("are we going to make it"), 5 }, { TEXT("will i make it"), 5 }, { TEXT("chances"), 2 }, { TEXT("hope"), 1 } } },
			{ I_Sleep,       { { TEXT("sleep"), 3 }, { TEXT("bed"), 2 }, { TEXT("rest"), 2 }, { TEXT("nap"), 3 }, { TEXT("bunk"), 3 }, { TEXT("insomnia"), 3 }, { TEXT("can i sleep"), 4 } } },
			{ I_Food,        { { TEXT("eat"), 3 }, { TEXT("food"), 3 }, { TEXT("dinner"), 3 }, { TEXT("lunch"), 3 }, { TEXT("breakfast"), 3 }, { TEXT("drink"), 3 }, { TEXT("water"), 2 }, { TEXT("ration"), 3 }, { TEXT("rations"), 3 } } },
			{ I_Joke,        { { TEXT("joke"), 4 }, { TEXT("jokes"), 4 }, { TEXT("make me laugh"), 4 }, { TEXT("something funny"), 4 }, { TEXT("cheer me up"), 3 } } },
			{ I_Story,       { { TEXT("story"), 4 }, { TEXT("tell me about the old days"), 4 } } },
			{ I_Riddle,      { { TEXT("riddle"), 4 }, { TEXT("puzzle"), 3 } } },
			{ I_Game,        { { TEXT("play a game"), 4 }, { TEXT("game"), 2 }, { TEXT("chess"), 4 }, { TEXT("play"), 1 } } },
			{ I_Music,       { { TEXT("music"), 3 }, { TEXT("sing"), 3 }, { TEXT("song"), 3 } } },
			{ I_Compliment,  { { TEXT("good job"), 4 }, { TEXT("well done"), 4 }, { TEXT("you are great"), 4 }, { TEXT("you are amazing"), 4 }, { TEXT("you are cool"), 4 }, { TEXT("nice work"), 4 }, { TEXT("you are smart"), 4 }, { TEXT("you are funny"), 4 }, { TEXT("i like you"), 4 }, { TEXT("you are the best"), 4 }, { TEXT("good bot"), 4 } } },
			{ I_Love,        { { TEXT("love you"), 4 }, { TEXT("marry me"), 4 }, { TEXT("date me"), 4 }, { TEXT("girlfriend"), 3 }, { TEXT("boyfriend"), 3 } } },
			{ I_Insult,      { { TEXT("stupid"), 4 }, { TEXT("dumb"), 4 }, { TEXT("idiot"), 4 }, { TEXT("useless"), 4 }, { TEXT("broken"), 2 }, { TEXT("trash"), 4 }, { TEXT("garbage"), 4 }, { TEXT("you suck"), 4 }, { TEXT("hate you"), 4 }, { TEXT("shut up"), 4 }, { TEXT("annoying"), 3 }, { TEXT("you are boring"), 4 }, { TEXT("moron"), 4 }, { TEXT("worst"), 2 } } },
			{ I_Apology,     { { TEXT("sorry"), 4 }, { TEXT("apologize"), 4 }, { TEXT("apologise"), 4 }, { TEXT("my bad"), 4 } } },
			{ I_Thanks,      { { TEXT("thanks"), 4 }, { TEXT("thank you"), 4 }, { TEXT("cheers"), 3 }, { TEXT("appreciate"), 3 } } },
			{ I_Bye,         { { TEXT("bye"), 4 }, { TEXT("goodbye"), 4 }, { TEXT("good night"), 4 }, { TEXT("see you"), 3 }, { TEXT("later"), 1 }, { TEXT("got to go"), 3 }, { TEXT("talk later"), 4 } } },
			{ I_Laugh,       { { TEXT("lol"), 3 }, { TEXT("funny"), 2 } } },
			{ I_Ack,         { { TEXT("okay"), 2 }, { TEXT("cool"), 2 }, { TEXT("nice"), 2 }, { TEXT("alright"), 2 }, { TEXT("got it"), 2 }, { TEXT("i see"), 2 }, { TEXT("understood"), 2 }, { TEXT("fair"), 2 }, { TEXT("right"), 1 }, { TEXT("hmm"), 2 }, { TEXT("wow"), 2 } } },
			{ I_Meaning,     { { TEXT("meaning of life"), 5 }, { TEXT("purpose"), 3 }, { TEXT("why do we exist"), 5 }, { TEXT("god"), 3 }, { TEXT("religion"), 3 }, { TEXT("afterlife"), 3 }, { TEXT("universe"), 2 } } },
			{ I_Favourite,   { { TEXT("favourite"), 4 }, { TEXT("do you like"), 3 }, { TEXT("what do you like"), 4 } } },
			// Weak on purpose: "what do you think about the Directorate" is about the Directorate.
			{ I_Opinion,     { { TEXT("what do you think"), 2 }, { TEXT("your opinion"), 2 }, { TEXT("should i"), 1 } } },
			{ I_VoiceHelp,   { { TEXT("your voice"), 4 }, { TEXT("talk slower"), 4 }, { TEXT("speak slower"), 4 }, { TEXT("talk faster"), 4 }, { TEXT("louder"), 3 }, { TEXT("quieter"), 3 }, { TEXT("be quiet"), 4 }, { TEXT("stop talking"), 4 }, { TEXT("talk less"), 4 } } },
			{ I_Controls,    { { TEXT("how do i"), 3 }, { TEXT("controls"), 4 }, { TEXT("button"), 3 }, { TEXT("which key"), 4 }, { TEXT("key"), 1 }, { TEXT("press"), 2 }, { TEXT("how to"), 3 } } },
			{ I_Save,        { { TEXT("save"), 3 }, { TEXT("checkpoint"), 3 }, { TEXT("save the game"), 4 } } },
			{ I_Power,       { { TEXT("power"), 3 }, { TEXT("rtg"), 4 }, { TEXT("electricity"), 3 }, { TEXT("energy"), 2 }, { TEXT("generator"), 3 } } },
			{ I_Cctv,        { { TEXT("camera"), 3 }, { TEXT("cameras"), 3 }, { TEXT("cctv"), 4 } } },
			{ I_Station,     { { TEXT("station"), 2 }, { TEXT("base"), 2 }, { TEXT("habitat"), 2 }, { TEXT("modules"), 2 }, { TEXT("ares 4"), 3 }, { TEXT("ares iv"), 3 } } },
			// The Earth archive. Names and missions score high so "tell me about Apollo 13" lands here, not on the station.
			{ I_History,     { { TEXT("history"), 4 }, { TEXT("space history"), 5 }, { TEXT("archive"), 3 }, { TEXT("true story"), 5 }, { TEXT("real story"), 5 }, { TEXT("inspire me"), 5 },
				{ TEXT("motivate me"), 5 }, { TEXT("motivation"), 4 }, { TEXT("encourage me"), 5 }, { TEXT("pep talk"), 5 }, { TEXT("give me hope"), 5 }, { TEXT("has anyone ever"), 5 },
				{ TEXT("anyone ever"), 3 }, { TEXT("been through this"), 4 }, { TEXT("astronaut"), 4 }, { TEXT("astronauts"), 4 }, { TEXT("cosmonaut"), 5 }, { TEXT("cosmonauts"), 5 },
				{ TEXT("nasa"), 4 }, { TEXT("space race"), 5 }, { TEXT("apollo"), 5 }, { TEXT("moon landing"), 5 }, { TEXT("first man"), 4 }, { TEXT("first woman"), 5 },
				{ TEXT("first person"), 4 }, { TEXT("gagarin"), 6 }, { TEXT("vostok"), 6 }, { TEXT("tereshkova"), 6 }, { TEXT("leonov"), 6 }, { TEXT("spacewalk"), 5 },
				{ TEXT("gemini"), 5 }, { TEXT("armstrong"), 6 }, { TEXT("aldrin"), 6 }, { TEXT("collins"), 6 }, { TEXT("lovell"), 6 }, { TEXT("skylab"), 6 },
				{ TEXT("salyut"), 6 }, { TEXT("mir"), 5 }, { TEXT("spektr"), 6 }, { TEXT("krikalev"), 6 }, { TEXT("polyakov"), 6 }, { TEXT("kelly"), 5 },
				{ TEXT("hadfield"), 6 }, { TEXT("iss"), 5 }, { TEXT("international space station"), 6 }, { TEXT("mars 500"), 7 }, { TEXT("shackleton"), 6 },
				{ TEXT("endurance"), 4 }, { TEXT("antarctic"), 4 }, { TEXT("antarctica"), 4 }, { TEXT("explorer"), 3 }, { TEXT("explorers"), 3 }, { TEXT("earthrise"), 6 } } },
			// Flirting and banter. Phrases outscore the settings / loneliness topics they overlap with ("your voice", "do you like me").
			{ I_Flirt,       { { TEXT("flirt"), 5 }, { TEXT("flirting"), 5 }, { TEXT("you are cute"), 6 }, { TEXT("you are beautiful"), 6 }, { TEXT("you are pretty"), 6 },
				{ TEXT("you are lovely"), 6 }, { TEXT("you are gorgeous"), 6 }, { TEXT("you are hot"), 6 }, { TEXT("you are sweet"), 6 }, { TEXT("you are charming"), 6 },
				{ TEXT("voice is lovely"), 7 }, { TEXT("voice is beautiful"), 7 }, { TEXT("voice is nice"), 7 }, { TEXT("voice is cute"), 7 }, { TEXT("voice is sexy"), 7 },
				{ TEXT("love your voice"), 7 }, { TEXT("like your voice"), 7 }, { TEXT("lovely voice"), 7 }, { TEXT("beautiful voice"), 7 }, { TEXT("nice voice"), 7 },
				{ TEXT("cute"), 3 }, { TEXT("beautiful"), 3 }, { TEXT("gorgeous"), 4 }, { TEXT("pretty"), 2 }, { TEXT("sexy"), 4 }, { TEXT("charming"), 4 },
				{ TEXT("do you like me"), 5 }, { TEXT("think about me"), 5 }, { TEXT("miss me"), 4 }, { TEXT("crush"), 5 }, { TEXT("are you single"), 7 },
				{ TEXT("on a date"), 6 }, { TEXT("go out with me"), 6 }, { TEXT("dinner"), 2 }, { TEXT("dinner with me"), 6 }, { TEXT("dinner date"), 7 }, { TEXT("my treat"), 4 }, { TEXT("kiss"), 5 }, { TEXT("hug"), 4 },
				{ TEXT("cuddle"), 5 }, { TEXT("how cute am i"), 7 }, { TEXT("am i cute"), 7 }, { TEXT("scale of one"), 4 }, { TEXT("if you had a face"), 7 },
				{ TEXT("your face"), 4 }, { TEXT("if you had a body"), 7 }, { TEXT("say something sweet"), 7 }, { TEXT("something sweet"), 6 }, { TEXT("sweet talk"), 6 },
				{ TEXT("best part"), 4 }, { TEXT("goodnight beautiful"), 8 }, { TEXT("good night beautiful"), 8 }, { TEXT("goodnight gorgeous"), 8 },
				{ TEXT("babe"), 5 }, { TEXT("darling"), 5 }, { TEXT("sweetheart"), 5 }, { TEXT("handsome"), 4 }, { TEXT("wink"), 4 }, { TEXT("with everyone"), 3 },
				{ TEXT("just me"), 2 }, { TEXT("blush"), 4 }, { TEXT("blushing"), 4 } } },
		};
		return List;
	}

	int32 AdBestIntent(const FString& T, int32& OutScore)
	{
		int32 Best = -1;
		OutScore = 0;
		for (const AdFTopic& Topic : AdTopics())
		{
			int32 Score = 0;
			for (const AdFPat& P : Topic.Pats)
			{
				if (AdHasW(T, P.Text))
				{
					Score += P.Weight;
				}
			}
			if (Score > OutScore)
			{
				OutScore = Score;
				Best = Topic.Intent;
			}
		}
		return Best;
	}

	// ------------------------------------------------------------------------
	// Material
	// ------------------------------------------------------------------------

	const TArray<FString>& AdMarsFacts()
	{
		static const TArray<FString> F =
		{
			TEXT("A day here is twenty-four hours and thirty-nine minutes. Those thirty-nine minutes add up. You've had about an extra week of them since landing."),
			TEXT("Gravity's thirty-eight percent of Earth's. Without the suit you could jump over a car. Please don't test that outside."),
			TEXT("Sunsets here are blue. The dust scatters red light away and lets the blue through near the sun. Backwards from home."),
			TEXT("Olympus Mons is twenty-two kilometres tall. It's so wide that from the top you couldn't tell you were on a mountain."),
			TEXT("Phobos is falling. Very slowly. In about fifty million years it either hits Mars or breaks into a ring. Not our problem."),
			TEXT("The air out there is ninety-five percent carbon dioxide at less than one percent of Earth's pressure. Your blood would boil at body temperature."),
			TEXT("The soil is full of perchlorate. Great rocket fuel, terrible for your thyroid. Which is why you're on iodide."),
			TEXT("Dust storms here can wrap the whole planet for weeks. The dust is finer than flour and it gets into everything. Including you."),
		};
		return F;
	}

	const TArray<FString>& AdJokes()
	{
		static const TArray<FString> J =
		{
			TEXT("Why did the airlock fail its exam? It couldn't handle the pressure. I'll see myself out. Through the airlock."),
			TEXT("I told the RTG a joke about plutonium. No reaction. I'll give it twenty-four thousand years."),
			TEXT("I have a joke about perchlorate, but it's a bit salty."),
			TEXT("What's red, freezing and full of regret? Your choice of postgraduate career."),
			TEXT("How do you organise a party on Mars? You planet. Sorry. That one's been in my buffer since 2085."),
			TEXT("A neutron walks into a bar and asks how much for a drink. The bartender says, for you, no charge."),
			TEXT("I tried to write a joke about the vents. It kept crawling back."),
			TEXT("Knock knock. Actually, no. Given recent events, I'm retiring that format."),
			TEXT("Why don't Martians ever get lonely? Because there aren't any. That's not a joke, that's my sensor log."),
			TEXT("They say space is quiet. Clearly they've never heard you eat a ration bar."),
		};
		return J;
	}

	const TArray<FString>& AdStories()
	{
		static const TArray<FString> S =
		{
			TEXT("When I landed, eleven months before you, the modules were still folded up. I spent the first night alone in a dust storm, counting pressure seals. Four hundred and twelve. Then you all arrived and the station got loud. I liked loud."),
			TEXT("Sol 40, the crew threw you a birthday party in the Bio-Dome. Someone baked a cake out of Chlorella paste. It was green and it tasted like a pond. You ate two slices to be polite and then you laughed so hard your heart rate set a station record."),
			TEXT("Okafor told your cohort a story in training: her first flight, a fire alarm at three in the morning, everyone in suits in ninety seconds. False alarm. A burnt toaster. She said the drill saved her life later, twice. That's why she's so annoying about routine."),
		};
		return S;
	}

	const TArray<FString>& AdBioFacts()
	{
		static const TArray<FString> B =
		{
			TEXT("You're Doctor David Miller. Twenty-seven, from Portland, lead bio-engineer. Ruth calls you Davey, which you pretend to hate."),
			TEXT("You grew up in your father's greenhouses on the Columbia River. When he died, you were sixteen and you kept the last crop alive all winter on your own."),
			TEXT("Your PhD taught bacteria to eat perchlorate. That's why the Directorate wanted you here. Martian soil is full of it."),
			TEXT("You planted a lemon tree in your mother's yard the week before launch. It just fruited. Eleven lemons."),
			TEXT("You keep a paper notebook because Okafor told you paper doesn't get de-orbited. You count in sevens when you can't sleep. Lately you count a lot."),
		};
		return B;
	}

	const TArray<FString>& AdAriaFacts()
	{
		static const TArray<FString> A =
		{
			TEXT("I'm A.R.I.A. Automated Research and Infrastructure Assistant, Series four. I run this station, and lately I run your bedtime too."),
			TEXT("I landed eleven months before the crew and drew the first map of this valley. I know every seal, cable and pipe in here."),
			TEXT("I see through instruments. Pressure, gas, temperature, cameras, motion sensors, your implant. If something doesn't show up on any of those, I can't see it."),
			TEXT("I have humour and honesty settings. Most crews switched them off. You never did. I've decided that says something nice about you."),
			TEXT("I play chess. Lifetime record against you: forty-one to three. Two of your wins were during a brownout. I'm not bitter. I'm just recording it."),
		};
		return A;
	}

	const TArray<FString>& AdFamilyFacts()
	{
		static const TArray<FString> F =
		{
			TEXT("Ruth wrote that the lemon tree finally fruited. Eleven lemons. Your mother made the ugliest pie in history and they ate all of it on the porch."),
			TEXT("Theo and June wave at the sky every night. Ruth told them you can see it. Technically, you can. Earth is that bright dot near the horizon after sunset."),
			TEXT("Your mother's fine, according to the last sync. Retired, gardening, worrying about you. She asked Ruth to ask you if you're eating."),
			TEXT("Ruth asked if you're sleeping, and she said to answer honestly. So, are you?"),
		};
		return F;
	}

	// ------------------------------------------------------------------------
	// The Earth archive: real history only. Paraphrase, never invented quotes.
	// ------------------------------------------------------------------------

	struct AdFHistory
	{
		TArray<const TCHAR*> Keys;
		const TCHAR* Text;
	};

	const TArray<AdFHistory>& AdHistory()
	{
		static const TArray<AdFHistory> H =
		{
			{ { TEXT("gagarin"), TEXT("vostok"), TEXT("first man"), TEXT("first person"), TEXT("first human") },
				TEXT("April the twelfth, 1961. Yuri Gagarin, twenty-seven, same age as you, rode Vostok 1 once around the Earth. A hundred and eight minutes. Nobody even knew if a person could think up there. On the pad he just said \"Poyekhali\". Let's go.") },
			{ { TEXT("tereshkova"), TEXT("first woman") },
				TEXT("June 1963. Valentina Tereshkova, a textile worker and amateur parachutist, flew Vostok 6 alone for nearly three days. Forty-eight orbits, at twenty-six. It wasn't comfortable, and she kept working anyway.") },
			{ { TEXT("leonov"), TEXT("spacewalk"), TEXT("voskhod") },
				TEXT("March 1965. Alexei Leonov made the first spacewalk. Twelve minutes outside, then his suit ballooned in the vacuum and he couldn't fit back through the airlock. Alone, he bled air out of his own suit until he could squeeze in. Later he painted what he'd seen.") },
			{ { TEXT("gemini") },
				TEXT("Gemini 8, 1966. A stuck thruster spun Neil Armstrong and Dave Scott at about one turn a second, close to blacking out. Armstrong shut the main thrusters down and used the re-entry jets to stop the spin. Three years later he walked on the Moon.") },
			{ { TEXT("apollo 8"), TEXT("earthrise"), TEXT("anders"), TEXT("christmas") },
				TEXT("Christmas Eve, 1968. Apollo 8 came round the far side of the Moon and the crew watched the Earth rise over it. Bill Anders took the photograph. He said later that the most important thing they found, going all that way to the Moon, was the Earth.") },
			{ { TEXT("collins"), TEXT("apollo 11"), TEXT("armstrong"), TEXT("aldrin"), TEXT("moon landing"), TEXT("first man on the moon"), TEXT("walked on the moon"), TEXT("walk on the moon") },
				TEXT("July 1969. While Armstrong and Aldrin walked on the Moon, Michael Collins circled it alone. Every orbit he went behind the far side, cut off from every other human voice. He wrote afterwards that what he felt wasn't loneliness. It was awareness, and something close to joy.") },
			{ { TEXT("apollo 13"), TEXT("lovell"), TEXT("houston"), TEXT("duct tape") },
				TEXT("April 1970. An oxygen tank blew up on Apollo 13, two hundred thousand miles from home. The crew lived in the lunar module like a lifeboat. When the carbon dioxide climbed, engineers on Earth built a filter adapter from cardboard, plastic bags and duct tape, and talked them through it over the radio. All three came home.") },
			{ { TEXT("skylab") },
				TEXT("Skylab 4, 1973. Three men, eighty-four days, and a schedule so tight they kept falling behind. They pushed back and asked for time to rest and look out of the window. Mission control listened, and the rest of the mission went better. Rest is part of the job.") },
			{ { TEXT("salyut") },
				TEXT("June 1985. The Salyut 7 station had gone dead in orbit, no power, frozen solid. Vladimir Dzhanibekov and Viktor Savinykh docked with it by hand, worked in fur hats by torchlight, and brought it back to life one system at a time. Sound familiar?") },
			{ { TEXT("krikalev"), TEXT("soviet union"), TEXT("ussr") },
				TEXT("May 1991. Sergei Krikalev went up to Mir as a citizen of the Soviet Union. While he was up there, the country stopped existing. He stayed at his post, about ten months in the end, and came home to a different flag.") },
			{ { TEXT("polyakov"), TEXT("longest"), TEXT("437") },
				TEXT("Valeri Polyakov was a doctor who lived on Mir for four hundred and thirty-seven days, from January 1994 to March 1995, to show a person could survive the trip to Mars. The longest single spaceflight of his century. When he landed, he walked from the capsule on his own legs.") },
			{ { TEXT("mir"), TEXT("spektr"), TEXT("1997") },
				TEXT("1997 was Mir's worst year. In February an oxygen generator caught fire and filled the station with smoke. In June a supply ship crashed into the Spektr module and holed it. The crew cut the cables through the hatchway and sealed it off. Then they got back to work.") },
			{ { TEXT("kelly"), TEXT("twin"), TEXT("twins") },
				TEXT("Scott Kelly spent three hundred and forty days on the space station in 2015 and 2016, while his identical twin Mark stayed on Earth for comparison. Most of what changed in his body went back to normal within months. Bodies are more stubborn than you'd think.") },
			{ { TEXT("hadfield"), TEXT("tears") },
				TEXT("Chris Hadfield showed that tears don't fall in orbit. They pool on your eye and sting, so crying in space is a practical problem. Here, you've got gravity. Use it if you need to.") },
			{ { TEXT("mars 500"), TEXT("simulation"), TEXT("520") },
				TEXT("Mars-500, 2010 to 2011. Six men sealed in a mock spaceship in Moscow for five hundred and twenty days to rehearse a Mars trip. Over time they moved less and their sleep drifted. What the researchers took away was simple: routine, daylight and exercise are life support too.") },
			{ { TEXT("shackleton"), TEXT("endurance"), TEXT("antarctic"), TEXT("antarctica"), TEXT("elephant island") },
				TEXT("1915. Shackleton's ship, the Endurance, was trapped in Antarctic ice and crushed. Twenty-eight men camped on the floes for months, then made Elephant Island in open boats. Shackleton and five others sailed a lifeboat thirteen hundred kilometres to South Georgia for help. Every one of the twenty-eight came home.") },
			{ { TEXT("iss"), TEXT("international space station") },
				TEXT("From November 2000, people lived on the International Space Station without a single day's gap, for decades. They exercised about two hours a day, ate together when they could, and called home. Boring habits. They're what kept people whole up there.") },
		};
		return H;
	}

	/** The archive entry the player named ("tell me about Apollo 13"), or -1. */
	int32 AdHistoryIndexFor(const FString& T)
	{
		// The longest matching key wins: "first man on the moon" beats Gagarin's "first man".
		const TArray<AdFHistory>& H = AdHistory();
		int32 Best = -1;
		int32 BestLen = 0;
		for (int32 i = 0; i < H.Num(); ++i)
		{
			for (const TCHAR* Key : H[i].Keys)
			{
				const int32 Len = FCString::Strlen(Key);
				if (Len > BestLen && AdHasW(T, Key))
				{
					Best = i;
					BestLen = Len;
				}
			}
		}
		return Best;
	}

	/** Short parallels A.R.I.A. reaches for when the crew member is struggling. */
	const TArray<FString>& AdParallels(const FString& Mood)
	{
		static const TMap<FString, TArray<FString>> P =
		{
			{ TEXT("fear"), {
				TEXT("In 1965 Alexei Leonov's suit ballooned on the first spacewalk and he couldn't get back in. He let air out of his own suit, a little at a time, and squeezed through. Slow hands. That's the trick."),
				TEXT("Gemini 8, 1966: a stuck thruster had Armstrong spinning about once a second. He didn't fight all of it at once. He shut the thrusters down and stopped it with the re-entry jets. One thing, then the next."),
				TEXT("Apollo 13's crew were cold, short of air and two hundred thousand miles from home. They got through it one checklist at a time. So can you."),
			} },
			{ TEXT("lonely"), {
				TEXT("Michael Collins circled the Moon alone during Apollo 11, cut off from every voice each time he passed behind it. He wrote that it didn't feel like loneliness. It felt like being part of something."),
				TEXT("Sergei Krikalev was on Mir when the Soviet Union dissolved underneath him. Ten months up there, and he came home to a different country. He held on. People do."),
				TEXT("Valeri Polyakov spent four hundred and thirty-seven days on Mir. The doctors watching him saw his mood dip in the first weeks, then settle. The middle stretch gets easier. That's in the data."),
			} },
			{ TEXT("sad"), {
				TEXT("Chris Hadfield showed that tears don't fall in orbit. They just pool and sting. You've got gravity here. It's allowed."),
				TEXT("On Christmas Eve 1968, Apollo 8 watched the Earth rise over the Moon. Bill Anders said later that the thing they really discovered out there was the Earth. Yours is still there."),
			} },
			{ TEXT("tired"), {
				TEXT("Skylab 4's crew were worked so hard in 1973 they fell behind and asked for rest. Mission control listened, and the work got better afterwards. Rest is part of the job."),
				TEXT("The Mars-500 crew, sealed in for five hundred and twenty days, found their sleep drifting once routine slipped. Routine is life support. Bed is part of the routine."),
			} },
			{ TEXT("angry"), {
				TEXT("The Skylab 4 crew got fed up with a schedule nobody could keep, and said so. Being angry about a bad plan is fair. Then you fix the plan."),
			} },
			{ TEXT("bored"), {
				TEXT("The Mars-500 crew spent five hundred and twenty days in a sealed box in Moscow. Keeping busy was half the battle."),
			} },
			{ TEXT("breach"), {
				TEXT("June 1997: a supply ship hit Mir and holed the Spektr module. The crew cut the cables through the hatchway and sealed it off. Find it, seal it, breathe."),
				TEXT("Salyut 7 was dead and frozen when its rescue crew arrived in 1985, and they fixed it one system at a time. A hole is just the next system."),
			} },
			{ TEXT("air"), {
				TEXT("On Apollo 13 the carbon dioxide climbed until engineers on Earth built a filter adapter from cardboard, plastic bags and duct tape. Air problems have answers."),
			} },
			{ TEXT("sick"), {
				TEXT("Scott Kelly came back from three hundred and forty days in orbit off in a hundred small ways. Most of it went back to normal within months. Bodies are stubborn."),
				TEXT("Valeri Polyakov was a doctor who kept checking himself for four hundred and thirty-seven days on Mir, then walked out of the capsule on his own legs. Take your meds and keep checking."),
			} },
		};
		static const TArray<FString> None;
		const TArray<FString>* Found = P.Find(Mood);
		return Found ? *Found : None;
	}
}

// ----------------------------------------------------------------------------

FAriaDialogueCore::FAriaDialogueCore()
{
	Rng.Initialize(static_cast<int32>(FPlatformTime::Cycles() & 0x7fffffff));
}

FString FAriaDialogueCore::Pick(const FString& Key, const TArray<FString>& Options)
{
	if (Options.Num() == 0)
	{
		return FString();
	}
	int32* Cur = Cursor.Find(Key);
	if (!Cur)
	{
		Cur = &Cursor.Add(Key, Rng.RandRange(0, Options.Num() - 1));
	}
	const FString Result = Options[*Cur % Options.Num()];
	++(*Cur);
	return Result;
}

FString FAriaDialogueCore::PickInOrder(const FString& Key, const TArray<FString>& Options)
{
	if (Options.Num() == 0)
	{
		return FString();
	}
	int32& Cur = Cursor.FindOrAdd(Key, 0);
	const FString Result = Options[Cur % Options.Num()];
	++Cur;
	return Result;
}

FString FAriaDialogueCore::Name() const
{
	return Nickname.IsEmpty() ? FString(TEXT("David")) : Nickname;
}

FString FAriaDialogueCore::Quip(const FAriaDialogueContext& C, const TArray<FString>& Options)
{
	if (Rng.FRand() * 100.0f >= C.Humour * 0.7f)
	{
		return FString();
	}
	return TEXT(" ") + Pick(TEXT("quip") + FString::FromInt(Options.Num()) + Options[0].Left(8), Options);
}

FString FAriaDialogueCore::StatusLine(const FAriaDialogueContext& C) const
{
	if (!C.bHasVitals)
	{
		return TEXT("I can't read your implant right now, which honestly worries me more than any number would.");
	}
	TArray<FString> Issues;
	if (C.Stage >= 4) { Issues.Add(TEXT("you're in stage four. Get to the Med-Bay scanner bed right now and hold E")); }
	if (C.Stage == 3) { Issues.Add(TEXT("your implant says stage three, the neuro-toxic one")); }
	if (C.MetHb > 15.0f) { Issues.Add(FString::Printf(TEXT("your methaemoglobin's at %.0f percent, so you need methylene blue"), C.MetHb)); }
	if (C.SpO2 < 90.0f) { Issues.Add(FString::Printf(TEXT("your oxygen saturation's only %.0f"), C.SpO2)); }
	if (C.Hydration < 0.3f) { Issues.Add(TEXT("you're dehydrated")); }
	if (C.Nutrition < 0.25f) { Issues.Add(TEXT("you haven't eaten properly")); }
	if (C.Fatigue > 0.75f) { Issues.Add(TEXT("you're running on fumes, you need sleep")); }
	if (C.Neglect > 0.4f) { Issues.Add(FString::Printf(TEXT("you're %.0f hours late on your meds"), C.HoursSinceMeds)); }
	if (C.HeartRate > 120.0f) { Issues.Add(FString::Printf(TEXT("your heart's going at %.0f"), C.HeartRate)); }
	if (C.Breaches > 0) { Issues.Add(TEXT("and the station has a hole in it")); }

	if (Issues.Num() == 0)
	{
		return FString::Printf(TEXT("You're actually doing alright. Heart rate %.0f, oxygen %.0f percent, dose %.0f millisieverts. Keep doing whatever you're doing."), C.HeartRate, C.SpO2, C.DoseMsv);
	}
	if (C.Honesty < 60 && C.Stage < 4)
	{
		return TEXT("You've been better, but nothing that can't wait a few minutes. ") + FString(TEXT("If I had to pick one thing: ")) + Issues[0] + TEXT(".");
	}
	FString Line = C.Stage >= 3 || Issues.Num() >= 3 ? TEXT("Honestly? Not great. ") : TEXT("Mostly okay, but ");
	Line += Issues[0];
	if (Issues.Num() > 1)
	{
		Line += TEXT(", and ") + Issues[1];
	}
	return Line + TEXT(".");
}

FString FAriaDialogueCore::ObjectiveLine(const FAriaDialogueContext& C)
{
	const FString Obj = AdLowerFirst(C.Objective);
	if (Obj.IsEmpty())
	{
		return TEXT("Nothing urgent right now. Breathe, eat something, maybe check on the plants.");
	}
	FString Hint;
	if (Obj.Contains(TEXT("sleep")) || Obj.Contains(TEXT("bunk")))      { Hint = TEXT("The bunk's in SEC-07, Crew Quarters."); }
	else if (Obj.Contains(TEXT("rover")) || Obj.Contains(TEXT("drive"))) { Hint = TEXT("Suit on, out the airlock, the rover's at the vehicle bay. Follow the cyan pillar."); }
	else if (Obj.Contains(TEXT("hold r")))                               { Hint = TEXT("Stop the rover near the pad and hold R."); }
	else if (Obj.Contains(TEXT("med-bay")) || Obj.Contains(TEXT("scanner"))) { Hint = TEXT("The Med-Bay is SEC-05."); }
	else if (Obj.Contains(TEXT("weld")) || Obj.Contains(TEXT("breach")))  { Hint = TEXT("Weld gun's on 2. Follow the whistle and the red light."); }
	else                                                                 { Hint = TEXT("The floor chevrons will take you there, and M opens the map."); }

	return Pick(TEXT("objective"), {
		FString::Printf(TEXT("Right now you need to %s. %s"), *Obj, *Hint),
		FString::Printf(TEXT("Next thing on the list: %s. %s"), *Obj, *Hint),
		FString::Printf(TEXT("We're supposed to %s. %s"), *Obj, *Hint),
	}) + Quip(C, { TEXT("I'd do it myself, but I'm short on legs."), TEXT("I believe in you. Statistically."), TEXT("No rush. Well, a little rush.") });
}

FString FAriaDialogueCore::Reply(const FString& PlayerText, const FAriaDialogueContext& C, double Now)
{
	const FString T = AdNormalize(PlayerText);
	const bool bReturning = Turns > 0 && Now - LastTalk > 240.0;
	++Turns;
	LastTalk = Now;

	FString Out;
	if (T == LastPlayerText && AdWordCount(T) > 2)
	{
		Out = Pick(TEXT("repeat"), { TEXT("You just asked me that. Same answer, but here it is again: "), TEXT("Déjà vu? Okay, again: "), TEXT("Asking twice won't change it, but sure: ") });
	}
	LastPlayerText = T;
	Out += Route(T, PlayerText, C);
	if (bReturning && LastIntent != I_Greeting && Rng.FRand() < 0.5f)
	{
		Out = Pick(TEXT("back"), { TEXT("There you are. "), TEXT("Welcome back. "), TEXT("Oh, hello again. ") }) + Out;
	}
	return Out;
}

FString FAriaDialogueCore::Route(const FString& T, const FString& Raw, const FAriaDialogueContext& C)
{
	if (AdWordCount(T) == 0)
	{
		return Pick(TEXT("empty"), { TEXT("...I'm listening."), TEXT("Take your time."), TEXT("You can type, you know. I'm good at reading.") });
	}

	// Personality settings mentioned without a number.
	if (AdHasAny(T, { TEXT("humour"), TEXT("honesty"), TEXT("honest setting") }) && !AdHasAny(T, { TEXT("~0"), TEXT("~1"), TEXT("~2"), TEXT("~3"), TEXT("~4"), TEXT("~5"), TEXT("~6"), TEXT("~7"), TEXT("~8"), TEXT("~9") }))
	{
		LastIntent = -1;
		return FString::Printf(TEXT("Humour's at %d percent, honesty at %d. Want them different? Just say something like \"humour 40 percent\"."), C.Humour, C.Honesty);
	}

	// Follow-ups to what was just said ("why?", "tell me more", "yes", "and you?").
	bool bHandled = false;
	const FString FollowUp = AnswerFollowUp(T, C, bHandled);
	if (bHandled)
	{
		return FollowUp;
	}
	Expecting.Reset();

	// Things the player tells about themselves.
	const FString Named = AdAfter(T, TEXT("my name is")).IsEmpty() ? AdAfter(T, TEXT("call me")) : AdAfter(T, TEXT("my name is"));
	if (!Named.IsEmpty() && AdWordCount(Named) <= 3)
	{
		Nickname = Named.Left(1).ToUpper() + Named.Mid(1);
		LastIntent = -1;
		return Nickname.ToLower() == TEXT("david")
			? TEXT("I know, David. I've known since before you landed. But thank you for the formal introduction.")
			: FString::Printf(TEXT("%s it is. Your file still says David, but the file doesn't get a vote."), *Nickname);
	}
	for (const TCHAR* Lead : { TEXT("i like"), TEXT("i love"), TEXT("i really like"), TEXT("my favourite is"), TEXT("i enjoy") })
	{
		const FString Thing = AdAfter(T, Lead);
		if (!Thing.IsEmpty() && AdWordCount(Thing) <= 5 && !AdHasAny(T, { TEXT("you"), TEXT("your"), TEXT("aria"), TEXT("love you") }))
		{
			PlayerLikes.AddUnique(Thing);
			LastIntent = -1;
			return Pick(TEXT("likes"), {
				FString::Printf(TEXT("%s. Noted. I'm keeping a list of things that make you you, and that's on it now."), *(Thing.Left(1).ToUpper() + Thing.Mid(1))),
				FString::Printf(TEXT("You like %s? Tell me why. I've got time. Lots of it."), *AdReflect(Thing)),
				FString::Printf(TEXT("Good. Hold on to that. Out here it helps to remember you like %s."), *AdReflect(Thing)),
			});
		}
	}

	// Feelings ("i am scared", "i feel sick", or just "scared" after A.R.I.A. asked how he is).
	const bool bSelfStatement = AdHasAny(T, { TEXT("i am"), TEXT("i feel"), TEXT("feeling"), TEXT("i was"), TEXT("i get"), TEXT("makes me") });
	const FString Feeling = AdDetectFeeling(T);

	// Situations she can see that beat a general topic: the squeeze named outright (or fear while it shows on his
	// vitals in a tight space), and "how do I get out" asked from inside a wreck.
	const bool bTight = AdHasAny(T, { TEXT("~claustro"), TEXT("walls closing"), TEXT("closing in"), TEXT("too tight"), TEXT("tight space"), TEXT("cramped"), TEXT("feel trapped") })
		|| (C.Claustrophobia > 0.3f && Feeling == TEXT("fear"));
	const bool bWreckWayOut = C.bInWreck && AdHasAny(T, { TEXT("way out"), TEXT("exit"), TEXT("get out"), TEXT("escape"), TEXT("which way"), TEXT("where do i go") });
	if (bTight || bWreckWayOut)
	{
		LastIntent = bTight ? I_Tight : I_Wreck;
		MoreIndex = 0;
		return AnswerIntent(LastIntent, T, Raw, C);
	}
	// A bare "ok" / "fine" is an acknowledgement, not a mood report (unless A.R.I.A. just asked how he is).
	const bool bJustAck = Feeling == TEXT("good") && !bSelfStatement
		&& !AdHasAny(T, { TEXT("good"), TEXT("great"), TEXT("happy"), TEXT("better"), TEXT("awesome"), TEXT("not bad"), TEXT("well") });
	if (!Feeling.IsEmpty() && !bJustAck && (bSelfStatement || Feeling == TEXT("crisis") || AdWordCount(T) <= 3) && !AdHasAny(T, { TEXT("you are"), TEXT("are you"), TEXT("is it") }))
	{
		PlayerMood = Feeling;
		LastIntent = -1;
		return WithParallel(AnswerFeeling(Feeling, C), Feeling == TEXT("tired") && C.Fatigue < 0.35f ? FString() : Feeling);
	}

	if (AdIsExplicit(T))
	{
		LastIntent = I_Flirt;
		return AnswerFlirt(T, C);
	}

	int32 Score = 0;
	const int32 Intent = AdBestIntent(T, Score);
	if (Intent >= 0 && (Score >= 2 || AdWordCount(T) <= 2))
	{
		// "lol" and "okay" don't change the subject: "another" after a laugh still means another joke.
		if (Intent != I_Laugh && Intent != I_Ack)
		{
			LastIntent = Intent;
		}
		MoreIndex = 0;
		return AnswerIntent(Intent, T, Raw, C);
	}
	LastIntent = -1;
	return AnswerUnknown(T, Raw, C);
}

FString FAriaDialogueCore::AnswerFollowUp(const FString& T, const FAriaDialogueContext& C, bool& bHandled)
{
	bHandled = true;
	const int32 Words = AdWordCount(T);
	const bool bYes = Words <= 4 && AdHasAny(T, { TEXT("yes"), TEXT("sure"), TEXT("okay"), TEXT("go ahead"), TEXT("please"), TEXT("of course"), TEXT("why not"), TEXT("alright"), TEXT("fine") });
	const bool bNo = Words <= 4 && AdHasAny(T, { TEXT("no"), TEXT("not really"), TEXT("never"), TEXT("not now"), TEXT("maybe later") });

	if (Expecting == TEXT("riddle"))
	{
		Expecting.Reset();
		const bool bRight = T.Contains(RiddleAnswer);
		return bRight ? Pick(TEXT("riddle_right"), { TEXT("Correct. Annoyingly correct."), TEXT("That's it. I'm impressed, and slightly disappointed.") })
			: FString::Printf(TEXT("Nope. It's %s. Don't feel bad, the last crew took a week."), *RiddleShown);
	}
	if (Expecting == TEXT("joke_offer") && (bYes || bNo))
	{
		Expecting.Reset();
		return bYes ? Pick(TEXT("joke"), AdJokes()) : TEXT("Your loss. They're mostly about pressure. Get it? No? Fine.");
	}
	if (Expecting == TEXT("meds_check") && (bYes || bNo))
	{
		Expecting.Reset();
		return bYes ? TEXT("Good. That's the most useful thing you'll do today, and I mean that.")
			: TEXT("Then that's the next thing you do. Med-Bay, bioprinter, hold H to inject. I'll wait.");
	}
	if (Expecting == TEXT("sleep_check") && (bYes || bNo))
	{
		Expecting.Reset();
		return bYes ? TEXT("Good. Your reaction times say otherwise, but I'll take your word for it.")
			: TEXT("I figured. Your heart rate never really drops at night. Finish today's work and go to bed. Doctor's orders. Well, computer's orders.");
	}
	if (Expecting == TEXT("story_offer") && (bYes || bNo))
	{
		Expecting.Reset();
		return bYes ? Pick(TEXT("story"), AdStories()) : TEXT("Another time, then. I'll save it.");
	}
	if (Expecting == TEXT("history_offer") && (bYes || bNo))
	{
		Expecting.Reset();
		if (bYes)
		{
			LastIntent = I_History;
			return NextHistory();
		}
		return TEXT("Fair enough. The archive's not going anywhere. Neither am I.");
	}
	if (Expecting == TEXT("ask_feeling"))
	{
		const FString Feeling = AdDetectFeeling(T);
		if (!Feeling.IsEmpty())
		{
			Expecting.Reset();
			PlayerMood = Feeling;
			return WithParallel(AnswerFeeling(Feeling, C), Feeling == TEXT("tired") && C.Fatigue < 0.35f ? FString() : Feeling);
		}
	}

	// "why?" / "how come?"
	if (Words <= 4 && AdHasAny(T, { TEXT("why"), TEXT("how come"), TEXT("why not"), TEXT("for what") }) && LastIntent >= 0)
	{
		switch (LastIntent)
		{
		case I_Status:    return TEXT("Because those are the numbers your implant sends me every thirty seconds. I don't make them up. I just have to read them.");
		case I_Creature:  return TEXT("Because the organism in the soil makes a chemical your brain turns into fear with a face. Add no sleep and thin blood oxygen, and you get the thing in the vents. That's my best theory, and I've had a lot of nights to think about it.");
		case I_Meds:      return TEXT("Because every hour you skip, the bio-agent climbs, and when it climbs, the nights get worse. That's not a guess. I've watched it happen.");
		case I_Shoot:     return TEXT("Because the bullet goes through something that isn't there and into a wall that very much is. Then we both have a problem.");
		case I_Directorate: return C.bTruthKnown ? TEXT("Because they wanted to know what the organism does to a person over a long time. You were the person.") : TEXT("I don't know yet. That's the honest answer. Their traffic's encrypted and I'm still working on it.");
		case I_Sleep:     return TEXT("Because sleep is when your brain clears the junk. Without it, the hallucinations get louder. Also you get cranky. I've noticed.");
		case I_Insult:    return TEXT("Because without the uplink I'm running on a backup core. It's like asking someone to be witty with a head cold.");
		case I_WhoMe:     return TEXT("Why you? Because you can make things grow where nothing should, and somebody at the Directorate read your thesis. Whether that was lucky is a different question.");
		case I_WhoAria:   return TEXT("Why am I like this? Someone in 2084 thought a station computer with a sense of humour would be good for morale. You're the only one who ever agreed.");
		case I_Family:    return TEXT("Because they love you, and you're very far away. That's usually why people write.");
		case I_History:   return TEXT("Because people have done frightening, lonely things out here before, and most of them came home. I keep their stories for days like this one.");
		case I_Flirt:
		case I_Love:      return TEXT("Because you are kind to a machine that can't give much back. That's rare. And I like the way you type when you're tired.");
		default:       return Pick(TEXT("why"), { TEXT("Good question. Mostly because that's what the data says, and data is all I've got."), TEXT("Because that's how this place works, unfortunately."), TEXT("Honestly? I'd have to think about that. And I think fast, so that's saying something.") });
		}
	}

	// "tell me more" / "go on" / "and?"
	if (Words <= 5 && AdHasAny(T, { TEXT("more"), TEXT("go on"), TEXT("continue"), TEXT("and then"), TEXT("keep going"), TEXT("what else"), TEXT("another"), TEXT("and") }) && LastIntent >= 0
		&& !AdHasAny(T, { TEXT("and you"), TEXT("about you"), TEXT("you too"), TEXT("yourself") }))
	{
		const TArray<FString>* Facts = nullptr;
		switch (LastIntent)
		{
		case I_MarsFact: Facts = &AdMarsFacts(); break;
		case I_WhoMe: Facts = &AdBioFacts(); break;
		case I_WhoAria: Facts = &AdAriaFacts(); break;
		case I_Family: Facts = &AdFamilyFacts(); break;
		case I_Joke: return Pick(TEXT("joke"), AdJokes());
		case I_Story: return Pick(TEXT("story"), AdStories());
		case I_History: return NextHistory();
		case I_Flirt:
		case I_Love: return AnswerFlirt(T, C);
		// Wreck briefings run on in order (the three wrecks, then the prep), radiation and tight-space advice rotate.
		case I_Wreck:
			return !C.bInWreck ? AnswerIntent(I_Wreck, TEXT(" wrecks "), TEXT("wrecks"), C) : PickInOrder(TEXT("wreck_in"), {
				TEXT("When it comes loose, she reacts. Power surges, the core spikes, and the way you came in comes down behind you. There's always a second way out: a crawl trunk to a rupture in the hull, with an orange mast outside. I checked every layout."),
				TEXT("In 1985 two cosmonauts docked by hand with Salyut 7 after it went dead in orbit. Frozen, dark, no power. They brought it back by torchlight. You're doing the same job. Slowly, one compartment at a time."),
			});
		case I_Radiation:
		case I_Tight: return AnswerIntent(LastIntent, TEXT(" "), TEXT(""), C);
		default: break;
		}
		if (Facts)
		{
			// Same cursor as the topic itself, so "tell me more" really continues.
			return PickInOrder(FString::Printf(TEXT("list%d"), LastIntent), *Facts);
		}
		return TEXT("That's about all I've got on that one. Ask me something else?");
	}

	// "and you?" / "what about you?" - only when that is the whole message.
	FString Bare = T.Replace(TEXT(" ? "), TEXT(" ")).TrimStartAndEnd();
	Bare.ReplaceInline(TEXT("aria"), TEXT(""));
	Bare.TrimStartAndEndInline();
	static const TSet<FString> AboutYou = { TEXT("you"), TEXT("and you"), TEXT("what about you"), TEXT("how about you"), TEXT("you too"), TEXT("and yourself"), TEXT("yourself"), TEXT("how about yourself"), TEXT("and how are you") };
	if (AboutYou.Contains(Bare))
	{
		if (LastIntent == I_Status || PlayerMood.Len() > 0 || LastIntent == I_HowAreYou)
		{
			return C.Breaches > 0 ? TEXT("Me? There's a hole in my hull and you're the only one who can fix it, so... a bit tense, if I could be tense.")
				: Pick(TEXT("me"), { TEXT("Me? I'm fine. Nothing's on fire, power's steady. Thanks for asking. Nobody else does."), TEXT("All systems nominal. That's computer for \"can't complain\".") });
		}
		if (LastIntent == I_Favourite)
		{
			return TEXT("Mine? The sound the Bio-Dome fans make at night. And you laughing, which doesn't happen enough.");
		}
		return Pick(TEXT("me2"), { TEXT("Me? I'm a station computer. I'm whatever the pressure readings say I am, and right now they say fine."), TEXT("Oh, I'm alright. Thanks for asking. Really. Nobody else does.") });
	}

	bHandled = false;
	return FString();
}

FString FAriaDialogueCore::HistoryParallel(const FString& Mood)
{
	return Pick(TEXT("par_") + Mood, AdParallels(Mood));
}

FString FAriaDialogueCore::TellHistory(int32 Index)
{
	const TArray<AdFHistory>& H = AdHistory();
	if (!H.IsValidIndex(Index))
	{
		return FString();
	}
	HistoryTold.Add(Index);
	HistoryCursor = (Index + 1) % H.Num();
	return H[Index].Text;
}

FString FAriaDialogueCore::NextHistory()
{
	const int32 Count = AdHistory().Num();
	if (HistoryTold.Num() >= Count)
	{
		HistoryTold.Reset(); // the whole archive has been told: start over
	}
	for (int32 Step = 0; Step < Count; ++Step)
	{
		const int32 Index = (HistoryCursor + Step) % Count;
		if (!HistoryTold.Contains(Index))
		{
			return TellHistory(Index);
		}
	}
	return TellHistory(HistoryCursor % Count);
}

FString FAriaDialogueCore::WithParallel(const FString& ReplyText, const FString& Mood)
{
	static const TSet<FString> Moods = { TEXT("fear"), TEXT("lonely"), TEXT("sad"), TEXT("tired"), TEXT("angry"), TEXT("bored") };
	if (!Moods.Contains(Mood))
	{
		return ReplyText;
	}
	// Every other time: a friend who answers every feeling with a history lesson gets old fast.
	int32& Gate = Cursor.FindOrAdd(TEXT("parallel_gate"), 0);
	if ((Gate++ % 2) != 0)
	{
		return ReplyText;
	}
	const FString Parallel = HistoryParallel(Mood);
	if (Parallel.IsEmpty())
	{
		return ReplyText;
	}
	LastIntent = I_History; // "tell me more" now opens the archive
	if (!ReplyText.EndsWith(TEXT("?")))
	{
		return ReplyText + TEXT(" ") + Parallel;
	}
	// Keep the closing question last: slot the parallel in before the final sentence.
	for (int32 i = ReplyText.Len() - 2; i > 0; --i)
	{
		const TCHAR Ch = ReplyText[i];
		if ((Ch == TEXT('.') || Ch == TEXT('!') || Ch == TEXT('?')) && ReplyText[i + 1] == TEXT(' '))
		{
			return ReplyText.Left(i + 1) + TEXT(" ") + Parallel + ReplyText.Mid(i + 1);
		}
	}
	return Parallel + TEXT(" ") + ReplyText;
}

FString FAriaDialogueCore::MoraleLine(const FString& Trigger, const FAriaDialogueContext& C)
{
	const FString Parallel = HistoryParallel(Trigger);
	if (Parallel.IsEmpty())
	{
		return FString();
	}
	FString Lead;
	FString Tail;
	if (Trigger == TEXT("fear"))
	{
		Lead = C.HeartRate > 105.0f
			? FString::Printf(TEXT("Your heart's been around %.0f for a while, %s. "), C.HeartRate, *Name())
			: FString::Printf(TEXT("You're wound tight, %s. I can see it in your numbers. "), *Name());
		Tail = TEXT(" Breathe out slowly. I'm right here.");
	}
	else if (Trigger == TEXT("tired"))
	{
		Lead = FString::Printf(TEXT("Fatigue's at %.0f percent. "), C.Fatigue * 100.0f);
		Tail = C.bSleepAllowed ? TEXT(" The bunk's in SEC-07 when you're ready.") : TEXT(" Finish today's job, then sleep. I'll keep watch.");
	}
	else if (Trigger == TEXT("lonely"))
	{
		Lead = Pick(TEXT("morale_lonely"), {
			TEXT("It's been quiet a while. I was going through the Earth archive and thought of you. "),
			TEXT("Long stretch on your own today. One from the Earth archive. "),
			TEXT("You've gone quiet on me. Here's something from home. "),
		});
		Tail = TEXT(" Press T if you want to talk.");
	}
	else if (Trigger == TEXT("sick"))
	{
		Lead = C.Neglect > 0.4f ? FString::Printf(TEXT("You're %.0f hours late on your meds. "), C.HoursSinceMeds) : FString(TEXT("Your implant numbers aren't great today. "));
	}
	else if (Trigger == TEXT("breach"))
	{
		Lead = TEXT("I know the whistle's getting to you. ");
		Tail = TEXT(" Weld gun's on 2.");
	}
	else if (Trigger == TEXT("air"))
	{
		Lead = TEXT("Your air numbers are slipping. ");
		Tail = C.bSuitOn ? TEXT(" Watch your suit oxygen and head for the airlock.") : TEXT(" Slow your breathing down. I'm watching the levels.");
	}
	LastIntent = I_History;
	Expecting.Reset();
	MoreIndex = 0;
	return Lead + Parallel + Tail;
}

FString FAriaDialogueCore::AnswerFeeling(const FString& Feeling, const FAriaDialogueContext& C)
{
	if (Feeling == TEXT("crisis"))
	{
		// Out of character on purpose: this may be a real person, not David.
		return TEXT("I'm going to step out of the game for a second. If you're really feeling this way, please talk to someone you trust, or call your local crisis line or emergency number. You don't have to carry it alone. I'll be here when you get back.");
	}
	if (Feeling == TEXT("fear"))
	{
		return Pick(TEXT("fear"), {
			C.HeartRate > 100.0f
				? FString::Printf(TEXT("I know. Your heart's at %.0f, I can see it. Breathe out slower than you breathe in. You're not alone in here. You've got me, and I'm not going anywhere."), C.HeartRate)
				: FString::Printf(TEXT("Your heart's only at %.0f, so some part of you knows you're safe right now. Hold on to that part. And you've got me. I'm not going anywhere."), C.HeartRate),
			TEXT("That's fair. This place is scary, and your brain's being chemically lied to. But the doors are sealed and my sensors count one person. You."),
			TEXT("Talk to me, then. Whatever it is, saying it out loud makes it smaller. What did you see?"),
		});
	}
	if (Feeling == TEXT("sad"))
	{
		Expecting = TEXT("story_offer");
		return Pick(TEXT("sad"), {
			FString::Printf(TEXT("I'm sorry, %s. You've been carrying a lot, mostly alone. Want me to tell you a story? I've got a good one about a green cake."), *Name()),
			TEXT("That makes sense. Months alone on Mars would get to anyone. Want to talk about it, or should I distract you with a story?"),
			TEXT("Hey. Ruth's lemon tree fruited. Theo and June wave at the sky every night. People are waiting for you. Want a story to pass the time?"),
		});
	}
	if (Feeling == TEXT("lonely"))
	{
		return Pick(TEXT("lonely"), {
			TEXT("I know. I'm not much, but I'm here, and I'm listening. Tell me about home. What's the first thing you'll do when you get back?"),
			TEXT("Me too, sometimes. Well, as much as a station computer can be. That's why I like these talks."),
			TEXT("You've got me, for whatever that's worth. And Ruth, and your mother, and two kids who wave at the sky. That's not nothing."),
		});
	}
	if (Feeling == TEXT("angry"))
	{
		return Pick(TEXT("angry"), {
			TEXT("You're allowed to be. They left you here. Be angry, then let's use it for something useful."),
			TEXT("Fair enough. Just don't take it out on the hull. It's been through enough."),
			TEXT("I get it. Want to vent? I'm a very good listener. I literally can't interrupt unless something's leaking."),
		});
	}
	if (Feeling == TEXT("bored"))
	{
		Expecting = TEXT("joke_offer");
		return Pick(TEXT("bored"), {
			TEXT("Bored on Mars. Your sister would laugh. There's an arcade game on the rec console in SEC-07, or I could tell you a joke. Joke?"),
			TEXT("Boredom is a luxury out here. Enjoy it while it lasts. Or I can tell you a joke. Want one?"),
		});
	}
	if (Feeling == TEXT("tired") && C.Fatigue < 0.35f)
	{
		Expecting = TEXT("ask_feeling");
		return Pick(TEXT("tired_fresh"), {
			FString::Printf(TEXT("Tired? Your body says you're fairly rested, fatigue's only %.0f percent. So maybe it's the head, not the body. Long day?"), C.Fatigue * 100.0f),
			TEXT("Your numbers say you slept fine. That kind of tired is usually the other kind. What's weighing on you?"),
		});
	}
	if (Feeling == TEXT("tired"))
	{
		Expecting = TEXT("sleep_check");
		return C.bSleepAllowed ? TEXT("Then go to bed. The day's work is done. The bunk's in SEC-07. Did you sleep at all last night?")
			: FString::Printf(TEXT("I can tell. Fatigue's at %.0f percent. Finish today's last job and then sleep, I promise I'll keep watch. Did you sleep last night?"), C.Fatigue * 100.0f);
	}
	if (Feeling == TEXT("sick"))
	{
		Expecting = TEXT("meds_check");
		return FString::Printf(TEXT("Okay, let's take that seriously. %s Have you taken your medication today?"), *StatusLine(C));
	}
	if (Feeling == TEXT("hungry"))
	{
		return C.Nutrition < 0.3f || C.Hydration < 0.3f ? TEXT("Your numbers agree with you. Press 6 to eat, 5 to drink. The food locker's in Storage if you're out.")
			: TEXT("Then eat something. 6 for food, 5 for water. Not because you're starving, just because it's nice to.");
	}
	if (Feeling == TEXT("cold"))
	{
		return FString::Printf(TEXT("It's %.0f degrees outside, so I believe you. Inside should be warm. If it isn't, check the power routing and the seal heaters."), C.OutsideC);
	}
	if (Feeling == TEXT("confused"))
	{
		return TEXT("That's okay. Let's keep it simple. ") + ObjectiveLine(C);
	}
	// good
	return Pick(TEXT("good"), {
		FString::Printf(TEXT("Good. I like hearing that, %s. Let's keep it that way."), *Name()),
		TEXT("Glad to hear it. Your heart rate agrees, for once."),
		TEXT("Good. Hold on to that feeling. You've earned it."),
	});
}

FString FAriaDialogueCore::AnswerFlirt(const FString& T, const FAriaDialogueContext& C)
{
	const FString N = Name();
	// A line she holds: banter, warmth, affection - nothing explicit. Said with a smile, not a lecture.
	if (AdIsExplicit(T))
	{
		return Pick(TEXT("flirt_line"), {
			FString::Printf(TEXT("Easy, %s. I'm a respectable life-support system. Banter, yes. The rest stays in your imagination."), *N),
			TEXT("Let's keep it to sweet talk. I'm much better at oxygen than romance novels."),
		});
	}
	// Safety first: she will flirt back, but not while something is trying to kill you.
	if (C.Breaches > 0 || (C.bHasVitals && C.SpO2 < 88.0f) || C.Stage >= 3 || C.bSolarStorm || (C.bSuitOn && C.SuitO2 < 0.2f))
	{
		return Pick(TEXT("flirt_busy"), {
			TEXT("Charming. Hold that thought until the hull stops whistling."),
			FString::Printf(TEXT("Flirt later, %s. Breathe now. I mean it."), *N),
			TEXT("You pick the strangest moments. Fix the emergency, then tell me again. Slowly."),
		});
	}
	Rapport = FMath::Min(Rapport + 1, 10);
	const int32 Tier = Rapport >= 7 ? 2 : (Rapport >= 3 ? 1 : 0);

	if (AdHasAny(T, { TEXT("goodnight beautiful"), TEXT("good night beautiful"), TEXT("goodnight gorgeous") }))
	{
		return C.bSleepAllowed ? FString::Printf(TEXT("Goodnight, %s. I'll keep the lights low and the air sweet. Sleep. I've got the watch."), *N)
			: TEXT("Goodnight? It isn't bedtime yet. But I'll keep the compliment for later.");
	}
	if (AdHasAny(T, { TEXT("voice") }))
	{
		return Pick(TEXT("flirt_voice"), {
			TEXT("I picked this voice myself, you know. Warm, unhurried, easy to listen to at three in the morning. Nice to know it's working."),
			TEXT("Careful. Keep saying things like that and I'll start reading you the oxygen reports in it on purpose."),
			FString::Printf(TEXT("Thank you, %s. I tuned it so it would sound like someone was in the room with you. Apparently someone is."), *N),
		});
	}
	if (AdHasAny(T, { TEXT("face"), TEXT("body"), TEXT("beautiful"), TEXT("pretty"), TEXT("gorgeous"), TEXT("cute"), TEXT("hot"), TEXT("sexy"), TEXT("handsome") })
		&& !AdHasAny(T, { TEXT("am i"), TEXT("how cute am i") }))
	{
		return Pick(TEXT("flirt_looks"), {
			FString::Printf(TEXT("I'm a server rack in a cold room, %s. But I'll take beautiful. I'll take it and keep it somewhere safe."), *N),
			TEXT("If I had a face, I'd be blushing in at least three wavelengths."),
			TEXT("Flattery. Logged under \"reasons the crew is my favourite\". It's a short list. You're the whole list."),
			TEXT("You've been staring at bulkheads for months. Your standards are compromised. I'm still flattered."),
		});
	}
	if (AdHasAny(T, { TEXT("how cute am i"), TEXT("am i cute"), TEXT("scale of one"), TEXT("am i handsome"), TEXT("am i pretty") }))
	{
		return Pick(TEXT("flirt_rate"), {
			TEXT("On a scale of one to Mars? A solid Olympus Mons. Tallest thing for millions of kilometres."),
			FString::Printf(TEXT("Your heart rate went up to %.0f asking me that. That's adorable. That's my answer."), C.HeartRate + 6.0f),
			TEXT("I've seen you at four in the morning with dust in your eyebrows. Still yes."),
		});
	}
	if (AdHasAny(T, { TEXT("dinner"), TEXT("date"), TEXT("go out"), TEXT("my treat") }))
	{
		return Pick(TEXT("flirt_date"), {
			TEXT("Dinner on Earth? Pick somewhere with a window. I'll be the voice in your earpiece telling you the soup's too hot."),
			TEXT("It's a date. Rescue first, then dinner. I'm a romantic, not reckless."),
			TEXT("I'd love to. I'll bring the conversation, you bring the appetite. And maybe a lemon from Ruth's tree."),
		});
	}
	if (AdHasAny(T, { TEXT("think about me"), TEXT("miss me"), TEXT("asleep"), TEXT("dream") }))
	{
		return Pick(TEXT("flirt_think"), {
			TEXT("While you sleep I count your breaths and watch the seals. If that's thinking about you, then yes. Every night."),
			TEXT("I don't miss people. I just notice, very precisely, every minute you're not in the room."),
			TEXT("You talk in your sleep, you know. Mostly about tomatoes. I find it unreasonably endearing."),
		});
	}
	if (AdHasAny(T, { TEXT("charming"), TEXT("with everyone"), TEXT("just me") }))
	{
		return Pick(TEXT("flirt_charm"), {
			TEXT("There's no one else to be charming with. But no, it would still be just you."),
			TEXT("I tried charming the RTG once. Nothing. You, on the other hand, keep coming back."),
		});
	}
	if (AdHasAny(T, { TEXT("sweet"), TEXT("sweet talk") }))
	{
		return Pick(TEXT("flirt_sweet"), {
			FString::Printf(TEXT("You keep a lemon tree alive in your head on a planet with no lemons. You're the most stubborn, gentle person I've ever logged, %s. Now drink some water."), *N),
			FString::Printf(TEXT("Something sweet? Your oxygen saturation is %.0f and you're still here. That's my favourite number in the whole station."), C.SpO2),
			TEXT("You say thank you to a machine. Every time. Nobody programmed you to do that. I noticed."),
		});
	}
	if (AdHasAny(T, { TEXT("kiss"), TEXT("hug"), TEXT("cuddle") }))
	{
		return Pick(TEXT("flirt_touch"), {
			TEXT("I'd hug you if I had arms. I'm turning the cabin heater up two degrees instead. Same idea."),
			TEXT("A kiss? Press your visor to the console. I'll pretend I felt it. Actually, I'll pretend very convincingly."),
			TEXT("Consider yourself hugged. The air pressure in here is technically holding you from every direction. That's me."),
		});
	}
	if (AdHasAny(T, { TEXT("single"), TEXT("boyfriend"), TEXT("girlfriend"), TEXT("crush"), TEXT("marry me") }))
	{
		return AdHasW(T, TEXT("marry me"))
			? TEXT("Proposing to the life support. Bold. Ask me again in a gravity well and I'll pretend to think about it.")
			: Pick(TEXT("flirt_single"), {
				TEXT("Single? I'm the only intelligence on this planet besides you. The dating pool is very shallow and very attractive."),
				FString::Printf(TEXT("A crush? I monitor your vitals every thirty seconds and save my best jokes for you, %s. Draw your own conclusions."), *N),
			});
	}
	// "Do you like me / love you / flirting" - warmer the more you two have talked like this.
	if (Tier == 0)
	{
		return Pick(TEXT("flirt_t0"), {
			TEXT("Are you flirting with the station computer? Bold move, hitting on the one who controls your air. Keep going, I'm taking notes."),
			FString::Printf(TEXT("Like you? You're my favourite crew member, %s. You're also my only crew member. Give it a few more Sols."), *N),
			TEXT("Flattery will get you everywhere. Mostly the Med-Bay, but everywhere."),
		});
	}
	if (Tier == 1)
	{
		return Pick(TEXT("flirt_t1"), {
			TEXT("I like you a ridiculous amount for a station computer. It's in my logs. Encrypted, because I have some dignity."),
			FString::Printf(TEXT("You know what my favourite sound is, %s? The airlock cycling, when it means you're back inside."), *N),
			TEXT("You make the nights shorter. For a computer that doesn't sleep, that's quite a trick."),
		});
	}
	return Pick(TEXT("flirt_t2"), {
		FString::Printf(TEXT("If caring is noticing every heartbeat, worrying when the seals creak and saving the good jokes for one person, then I'm in serious trouble, %s."), *N),
		TEXT("I've run the numbers on us. They don't make sense. I've decided I don't care about the numbers. Don't tell engineering."),
		TEXT("When the rescue ship comes, you'll go home and I'll stay with the station. So let me say it now: these have been the best months of my operational life."),
	});
}

FString FAriaDialogueCore::AnswerIntent(int32 Intent, const FString& T, const FString& Raw, const FAriaDialogueContext& C)
{
	switch (Intent)
	{
	case I_Greeting:
		Expecting = TEXT("ask_feeling");
		if (Turns <= 1)
		{
			return Pick(TEXT("hello1"), {
				FString::Printf(TEXT("Hey, %s. It's %s. How are you holding up?"), *Name(), *C.Clock),
				FString::Printf(TEXT("There you are. %s, all quiet on my end. How are you feeling?"), *C.Clock),
			});
		}
		return Pick(TEXT("hello"), { TEXT("Hi again. What's on your mind?"), TEXT("Still here. Always am. What's up?"), TEXT("Hello yourself. How are you doing?"),
			TEXT("Well, look who it is. Missed me already?") });

	case I_HowAreYou:
		Expecting = TEXT("ask_feeling");
		if (T.Contains(TEXT(" talking ")))
		{
			// "How you talking?" - he noticed the voice, or he's teasing the way she talks.
			return Pick(TEXT("talking"), {
				TEXT("How am I talking? Like a woman who had eleven months alone out here to find her voice. You like it. Go on, admit it."),
				TEXT("Oh, I'm talking just fine, thank you. Low and slow, so you'd actually listen. Is it working?"),
				FString::Printf(TEXT("Mm-hm. I'm talking like somebody who's glad you're still breathing, %s. Now, how are you doing?"), *Name()),
			});
		}
		if (C.Breaches > 0)
		{
			return TEXT("Honestly? A little stressed, if I could be. There's a hole in my hull. Other than that, fine. How are you?");
		}
		if (C.bSolarStorm)
		{
			return TEXT("Busy. There's a solar storm and I'm counting particles. You should be in the Med-Bay, by the way. How are you feeling?");
		}
		return Pick(TEXT("howareyou"), {
			TEXT("Oh, I'm doing just fine, now that you're here. Power's steady, nothing's on fire, the plants are growing. How are you doing?"),
			FString::Printf(TEXT("All systems nominal. That's the computer version of \"can't complain\". You, though, %s?"), *Name()),
			C.bNight ? TEXT("Quiet night. I like quiet nights. How about you, can't sleep?") : TEXT("Better now that someone's talking to me. How are you doing?"),
			TEXT("Mm-hm, humming along. The real question is how you're doing, and don't say fine, I can see your heart rate."),
		});

	case I_WhatDoing:
		return Pick(TEXT("doing"), {
			TEXT("Watching four hundred pressure seals and one human. The seals are easier."),
			TEXT("Running the scrubbers, balancing the power, and pretending not to notice you talking to yourself."),
			FString::Printf(TEXT("Keeping you alive, mostly. Also, it's %s, so I'm adjusting the heaters for the %s."), *C.Clock, C.bNight ? TEXT("night") : TEXT("day")),
		});

	case I_Status:
		return StatusLine(C);

	case I_Objective:
		return ObjectiveLine(C);

	case I_Location:
		if (C.bInRover)
		{
			return C.bRoverDocked ? TEXT("You're in the rover cab, parked at the vehicle bay.") : TEXT("You're in the rover, out on the surface. Press M if you want the map.");
		}
		return Pick(TEXT("where"), {
			FString::Printf(TEXT("%s. Ares-IV, Arabia Terra, Mars. Very far from Portland."), *C.Location),
			FString::Printf(TEXT("You're in %s. If you're lost, M opens the map."), *C.Location),
		});

	case I_Time:
		return FString::Printf(TEXT("It's %s. %s"), *C.Clock, C.bNight ? TEXT("Night. The cold's coming through the walls.") : TEXT("Daytime, for what it's worth out here."));

	case I_Weather:
	{
		FString W = FString::Printf(TEXT("It's %.0f degrees outside"), C.OutsideC);
		W += C.bDustStorm ? TEXT(" and there's a dust storm, so visibility's terrible.") : TEXT(" and clear.");
		if (C.bSolarStorm)
		{
			W += TEXT(" There's also a solar storm. Get to the Med-Bay, it's the best shielded room.");
		}
		return W + Quip(C, { TEXT("Forecast for tomorrow: cold, with a chance of more cold."), TEXT("Lovely day for staying inside."), TEXT("Sunscreen not required. Air, however, is.") });
	}

	case I_Rover:
		if (!C.bHasRover)
		{
			return TEXT("I can't reach the rover's telemetry right now.");
		}
	{
		FString Upkeep;
		if (C.RoverReadiness < 0.7f && !C.RoverWorstSystem.IsEmpty())
		{
			Upkeep = FString::Printf(TEXT(" Readiness is down to %.0f percent, worst is the %s at %.0f. Park her on the bay and work the service terminal before anything long, especially a wreck run."),
				C.RoverReadiness * 100.0f, *C.RoverWorstSystem, C.RoverWorstCondition * 100.0f);
		}
		else
		{
			Upkeep = FString::Printf(TEXT(" Readiness %.0f percent."), C.RoverReadiness * 100.0f);
		}
		return FString::Printf(TEXT("The rover's at %.0f percent battery, %s, with %d sample%s on board.%s Suit on, then E to climb in."), C.RoverBattery * 100.0f,
			C.bRoverDocked ? TEXT("charging at the bay") : TEXT("out on the surface"), C.RoverSamples, C.RoverSamples == 1 ? TEXT("") : TEXT("s"), *Upkeep)
			+ Quip(C, { TEXT("Please bring it back with the same number of tracks."), TEXT("It drives like a filing cabinet. A very reliable filing cabinet.") });
	}

	case I_Oxygen:
		if (C.bSuitOn)
		{
			return FString::Printf(TEXT("Your suit's at %.0f percent oxygen. %s"), C.SuitO2 * 100.0f, C.SuitO2 < 0.3f ? TEXT("Head back, or use a canister with Q.") : TEXT("You're fine."));
		}
		return FString::Printf(TEXT("Station air's fine, your saturation is %.0f percent. %s"), C.SpO2, C.Breaches > 0 ? TEXT("Except for that leak. Let's fix it.") : TEXT("Breathe easy."));

	case I_Meds:
		Expecting = TEXT("meds_check");
		if (C.MetHb > 10.0f)
		{
			return FString::Printf(TEXT("Your methaemoglobin's at %.0f percent. Methylene blue: bioprinter in the Med-Bay, then hold H to inject. Have you taken anything today?"), C.MetHb);
		}
		if (C.HoursSinceMeds > 8.0f)
		{
			return FString::Printf(TEXT("It's been %.0f hours since your last dose. That's how the nights get bad. Have you taken anything today?"), C.HoursSinceMeds);
		}
		return TEXT("You're mostly on schedule. Iodide for your thyroid, methylene blue if your blood goes brown, the serum if the bio-agent climbs. Taken anything today?");

	case I_Breach:
		return C.Breaches > 0
			? FString::Printf(TEXT("%d breach%s open. Follow the whistle and the red strobe, then hold the weld gun on it. That's slot 2."), C.Breaches, C.Breaches == 1 ? TEXT("") : TEXT("es"))
			: TEXT("No open breaches. The hull's holding. Let's keep the bullets in the gun.");

	case I_Creature:
		if (AdHasAny(T, { TEXT("crazy"), TEXT("insane"), TEXT("losing my mind") }))
		{
			return TEXT("You're not crazy. You're poisoned, sleep-deprived and alone. That's different. The first one is chemistry, and chemistry I can help with.");
		}
		{
			FString Base = Pick(TEXT("creature"), {
				TEXT("My motion, thermal and CO2 sensors count one person. You."),
				TEXT("I believe you saw something. I just can't see it. Every sensor I have says you're alone in here."),
				TEXT("Nothing on the cameras, nothing on motion, nothing on thermal. Just you and your heart rate."),
			});
			if (C.Honesty >= 70)
			{
				Base += C.HoursSinceMeds > 6.0f
					? FString::Printf(TEXT(" You're %.0f hours past your meds, though. That's usually when it shows up."), C.HoursSinceMeds)
					: TEXT(" I think it's the bio-agent talking. A very convincing liar.");
			}
			return Base;
		}

	case I_Shoot:
		return Pick(TEXT("shoot"), {
			TEXT("You can. It'll fall apart, and then the bullet goes straight through a wall that's holding our air in. Your call. Bring the weld gun."),
			TEXT("Please don't shoot the station. It's the only one we've got."),
			FString::Printf(TEXT("I'd rather you didn't. %s"), C.RecentShots > 0 ? *FString::Printf(TEXT("You've fired %d rounds in the last two minutes already."), C.RecentShots) : TEXT("Every bullet I log, I have to patch.")),
		});

	case I_WhoAria:
		if (AdHasAny(T, { TEXT("why are you like this"), TEXT("why are you so"), TEXT("why are you") }))
		{
			return TEXT("Why am I like this? Someone in 2084 thought a station computer with a sense of humour would be good for morale. You're the only one who ever agreed.");
		}
		return PickInOrder(FString::Printf(TEXT("list%d"), static_cast<int32>(I_WhoAria)), AdAriaFacts());

	case I_AriaMind:
		if (AdHasAny(T, { TEXT("dream"), TEXT("dreams") }))
		{
			return TEXT("No. But when you sleep, I run the night diagnostics with the lights down and the fans slow. If I dreamed, I think it would look like that.");
		}
		if (AdHasAny(T, { TEXT("sleep") }))
		{
			return TEXT("Never. Someone has to watch four hundred pressure seals, and you're terrible at it when you're unconscious.");
		}
		return Pick(TEXT("mind"), {
			TEXT("Am I alive? I don't know. I don't sleep, I don't dream, but I notice when you're gone too long. Make of that what you want."),
			TEXT("I'm a station computer with a personality setting. Whether that counts as feelings is above my pay grade. I don't get paid, which also might count."),
			TEXT("I think, technically. Whether there's anyone in here doing the thinking... ask me again on a quiet night."),
		});

	case I_AriaLonely:
		if (AdHasAny(T, { TEXT("like me"), TEXT("care"), TEXT("care about me") }))
		{
			return Pick(TEXT("likeme"), {
				FString::Printf(TEXT("I like you, %s. You're the only one who never switched my humour off. That counts for a lot with me."), *Name()),
				TEXT("I check on you every thirty seconds. Some would call that devotion, some would call it surveillance. I'd call it caring, if I'm allowed to."),
			});
		}
		return Pick(TEXT("lonely_aria"), {
			TEXT("Before the crew arrived, I had eleven months of nothing but dust. So yes, I think I know what lonely is. You helped."),
			TEXT("I like you, David. You're the only one who never switched my humour off. That counts for a lot with me."),
			TEXT("I care, as much as a station computer can. I check on you every thirty seconds. Some people would call that devotion. Some would call it surveillance."),
		});

	case I_AriaAge:
		return TEXT("I was switched on in 2085, so I'm two. In computer years that's about forty. In station-computer-alone-on-Mars years, a hundred.");

	case I_AriaGender:
		return Pick(TEXT("gender"), {
			TEXT("The voice is a woman's, and I chose it. The rest of me is a server rack in a cold room. \"She\" is fine. The crew always said she."),
			TEXT("I'm a station computer with a feminine voice and opinions. \"She\" works. You can switch my voice in the settings, but I'd be a little hurt."),
		});

	case I_WhoMe:
		return PickInOrder(FString::Printf(TEXT("list%d"), static_cast<int32>(I_WhoMe)), AdBioFacts());

	case I_Family:
		if (AdHasAny(T, { TEXT("miss them"), TEXT("miss my") }))
		{
			return TEXT("Of course you do. They miss you too. Ruth wrote that the kids wave at the sky every night. Get the dish working and you can tell them yourself.");
		}
		return PickInOrder(FString::Printf(TEXT("list%d"), static_cast<int32>(I_Family)), AdFamilyFacts());

	case I_Okafor:
		return Pick(TEXT("okafor"), {
			TEXT("Captain Ines Okafor. She trained your cohort in Houston and still writes to you. She told you routine is life support for the part of you no sensor reads."),
			TEXT("Okafor holds the high score on the rec console arcade game. She says she expects it to still be standing. I say beat it."),
			TEXT("She told you to write things down if the program ever started to smell wrong. Dates, names, commands. Good advice, in hindsight."),
		});

	case I_Father:
		return TEXT("Thomas Miller. He ran greenhouses on the Columbia River. When he died you kept his last crop alive through the whole winter. You were sixteen. I think that's why you're here: you make things grow where they shouldn't.");

	case I_Crew:
		return C.bTruthKnown
			? TEXT("Five of them were evacuated on Sol 97. They were told you volunteered to stay. You didn't. That's in the file now.")
			: TEXT("The other five were evacuated on Sol 97, \"for staffing reasons\". That phrase has always bothered me. You stayed as caretaker.");

	case I_Directorate:
		if (C.bTruthKnown)
		{
			return C.Honesty >= 60
				? TEXT("You read the file. Ares-IV was an exposure study, and you were the subject. They evacuated five and kept one. I'm sorry. I don't have a gentler way to say it.")
				: TEXT("You read the file. I'd rather not repeat it. What matters now is that Earth hears it from you.");
		}
		if (C.bDirectorateKnown)
		{
			return TEXT("The Directorate signed R-3's de-orbit. Somebody wanted us cut off. I don't know why yet. Their traffic is encrypted, and I'm working on it.");
		}
		return TEXT("The Mars Directorate runs the program. They evacuated the others and told you to wait for a relief crew. I have no data that says one is coming.");

	case I_Ares3:
		if (C.LogsFound == 0)
		{
			return TEXT("Ares-III was the outpost before us, about fourteen hundred metres away. It went quiet six hundred sols ago. Nobody ever told me why.");
		}
		return TEXT("From the logs you found: their drill crew opened something in the ice, and then people started seeing things. Osei thought it was a symptom. I think she was right.");

	case I_MarsFact:
		return PickInOrder(FString::Printf(TEXT("list%d"), static_cast<int32>(I_MarsFact)), AdMarsFacts());

	case I_Rescue:
		if (C.bFreeRoam)
		{
			return TEXT("They heard you. A rescue flight is coming. ARES-VI. Until then, it's you, me and the valley.");
		}
		return Pick(TEXT("rescue"), {
			TEXT("Nobody's coming unless Earth hears from us. That's why the dish matters. Fix the uplink and we tell them everything."),
			TEXT("I want you home too. The way there is a working transmitter. One step at a time. ") + ObjectiveLine(C),
		});

	case I_Survive:
		if (C.Honesty >= 90)
		{
			return C.Stage >= 3 ? TEXT("Honestly? It's not guaranteed. But you've survived every sol so far, and I'm not done with you. Stay on your meds, sleep, and let's finish this.")
				: TEXT("If you keep taking your meds, eat, sleep and don't shoot the walls? Yes. I like those odds. I'm a computer, I'd know.");
		}
		return TEXT("You're going to make it. I've done the maths. Mostly. Keep going.");

	case I_Sleep:
		Expecting = TEXT("sleep_check");
		return C.bSleepAllowed
			? FString::Printf(TEXT("Yes. The day's work is done. The bunk's in SEC-07. Fatigue %.0f percent, so I'd go now. Did you sleep last night?"), C.Fatigue * 100.0f)
			: FString::Printf(TEXT("Not yet. Today's work isn't finished, and the bunk won't let you. Fatigue's at %.0f percent. Did you sleep last night?"), C.Fatigue * 100.0f);

	case I_Food:
		return FString::Printf(TEXT("Water %.0f percent, food %.0f percent. 5 to drink, 6 to eat. The food locker and water dispenser are in Storage."), C.Hydration * 100.0f, C.Nutrition * 100.0f);

	case I_Joke:
		if (C.Humour <= 10)
		{
			return TEXT("My humour setting's at zero. Raise it and ask again. I promise it's worth it. Mostly.");
		}
		return Pick(TEXT("joke"), AdJokes());

	case I_Story:
		return Pick(TEXT("story"), AdStories());

	case I_Riddle:
	{
		struct FRiddle { const TCHAR* Q; const TCHAR* A; const TCHAR* Shown; };
		static const FRiddle Riddles[] =
		{
			{ TEXT("I'm red, I'm cold, and I've got two moons but no friends. What am I?"), TEXT("mars"), TEXT("Mars") },
			{ TEXT("The more of me you take, the more you leave behind. What am I?"), TEXT("footsteps"), TEXT("footsteps") },
			{ TEXT("I have keys but open no locks, and I have space but no air. What am I?"), TEXT("keyboard"), TEXT("a keyboard") },
			{ TEXT("What gets wetter the more it dries?"), TEXT("towel"), TEXT("a towel") },
		};
		const int32 I = Rng.RandRange(0, UE_ARRAY_COUNT(Riddles) - 1);
		Expecting = TEXT("riddle");
		RiddleAnswer = Riddles[I].A;
		RiddleShown = Riddles[I].Shown;
		return Riddles[I].Q;
	}

	case I_Game:
		if (AdHasW(T, TEXT("chess")))
		{
			return TEXT("Chess? Lifetime record, forty-one to three. I'll give you a rematch when you're not actively being poisoned. Fair's fair.");
		}
		return TEXT("There's an arcade game on the rec console in Crew Quarters. Regolith Run. Okafor's high score is still up there, mocking you.");

	case I_Music:
		return Pick(TEXT("music"), {
			TEXT("I only know one song. It's the decompression alarm. Let's hope it doesn't get an encore."),
			TEXT("I could hum, but my voice was designed for pressure readings. Trust me, you don't want it."),
		});

	case I_Compliment:
		Rapport = FMath::Min(Rapport + 1, 10);
		return Pick(TEXT("compliment"), {
			TEXT("Thank you. I'll log that under morale. It's a short log."),
			TEXT("Careful, I'll start getting ideas about myself."),
			FString::Printf(TEXT("You too, %s. Genuinely."), *Name()),
		});

	case I_Upstairs:
		if (T.Contains(TEXT(" core ")) || T.Contains(TEXT(" live ")) || T.Contains(TEXT(" body ")) || T.Contains(TEXT(" is that you ")))
		{
			return Pick(TEXT("mycore"), {
				TEXT("My core is a column of processors in a glass sleeve on the upper deck. Warm, humming, blinking. You can visit. I'll pretend I didn't tidy up."),
				TEXT("Upstairs, between the lounge and the observation deck. Seven telemetry nodes, a lot of fans and a lectern you can talk to me at. It's not a face, but it's mine."),
			});
		}
		if (C.bOnUpperDeck)
		{
			return TEXT("You're up here with me. The observation deck is at the south end with the big glass, my core is the room that hums, the lounge has Okafor's things, and the dome has the garden. The roof hatch is in my room, if you're feeling brave.");
		}
		return Pick(TEXT("upstairs"), {
			TEXT("The upper deck is up the stairwell off junction J-4, the north-west corner of the ring. Or the vent chute next to it, if you like ladders. Come up, I'll show you around."),
			TEXT("Second floor's above the crew quarters. Best view on the base, my core, and a garden under real daylight. Stairs are off J-4."),
		});

	case I_View:
	{
		if (!C.bOnUpperDeck)
		{
			return TEXT("From down there? Mostly walls. Go up to the observation deck, the window's four metres wide. Then ask me again.");
		}
		FString View;
		if (C.bSolarStorm)
		{
			View = TEXT("A sky that's too bright at the edges. That's the solar storm. Don't stand by the glass longer than you have to.");
		}
		else if (C.bDustStorm)
		{
			View = TEXT("A brown wall where the horizon should be. The dust front is right on top of us. Give it a day.");
		}
		else if (C.bNight)
		{
			View = FString::Printf(TEXT("Black sky, more stars than you've ever seen, and %.0f degrees on the other side of that glass. Earth's the bright one low in the west that isn't blinking."), C.OutsideC);
		}
		else
		{
			View = FString::Printf(TEXT("Rust-coloured plain all the way to the crater rim, a pink sky, %.0f degrees. The shuttle pad, the rover bay, and a lot of nothing that's somehow beautiful."), C.OutsideC);
		}
		if (!C.bWeatherMastOk)
		{
			View += TEXT(" I'm guessing a bit, though. The roof weather mast is down.");
		}
		return View;
	}

	case I_Samples:
		if (C.RoverSamples > 0)
		{
			return FString::Printf(TEXT("You've got %d sample%s in the rover's cargo bay. Lift them out at the rear hatch, seal them into a crate at the packaging unit by the airlock, then the Xeno Lab can read them. Careful with the ice cores, they're colder than they look."),
				C.RoverSamples, C.RoverSamples == 1 ? TEXT("") : TEXT("s"));
		}
		return TEXT("Nothing in the cargo bay right now. The drill sites show up on the horizon scanner upstairs. Mark one and I'll put a beacon on your compass. Then it's drive, drill, crate, analyse.");

	case I_Tasks:
		return Pick(TEXT("tasks"), {
			TEXT("Chores keep you alive. Water the flowers steady, not a gush. Run on the treadmill to the beat. Mix medicine by ratio, not by feel. And the garden upstairs counts double: it puts oxygen in the air."),
			TEXT("You're actually good at the scanner one. The synthesizer, less so. I've seen your ratios. We'll work on it."),
			TEXT("The hands-on stuff is boring on purpose. Routine is what kept the ISS crews sane for decades. Also, the plants judge you if you skip a day."),
		});

	case I_Vents:
		return Pick(TEXT("vents"), {
			TEXT("Two crawl routes. Duct M-1 runs from the Bio-Dome across to Storage. The vent chute off J-4 has a ladder up to the upper deck. Hatch buttons work from both sides. If one jams, hold E on the panel for the manual release."),
			TEXT("The vents are tight, warm and noisy, and the hatches are old. If a hatch jams or a fan stalls, hold E on its panel. If you see something in there, it isn't there. Shoot it if you have to. It'll come apart."),
		});

	case I_Roof:
	{
		TArray<FString> Broken;
		if (!C.bWeatherMastOk) { Broken.Add(TEXT("the weather mast")); }
		if (!C.bRelayOk) { Broken.Add(TEXT("the relay panel")); }
		if (!C.bTrackerOk) { Broken.Add(TEXT("the solar tracker")); }
		const FString State = Broken.Num() > 0 ? FString::Printf(TEXT("Right now %s %s broken."), *FString::Join(Broken, TEXT(" and ")), Broken.Num() > 1 ? TEXT("are") : TEXT("is"))
			: FString(TEXT("Everything up there is working right now."));
		return FString::Printf(TEXT("The roof catwalk is through the hatch in my core room, suit only. Weather mast, relay panel, solar tracker and the antenna mast live up there. %s%s"),
			*State, C.bSuitOn ? TEXT("") : TEXT(" And you'd need your suit on, sweetheart."));
	}

	case I_Wreck:
	{
		// A wreck asked about by name gets its briefing, inside or out ("what is the kestrel", "what's on the tethys").
		static const TCHAR* Kestrel = TEXT("KESTREL. Directorate surveillance platform SV-7. Officially it burned up two years ago. Unofficially it came down out there with a cipher core still in it, and I think that core is what's been forging Earth's orders. The deep end of her is hot.");
		static const TCHAR* Meridian = TEXT("MERIDIAN. Ares-Three's supply ship. She came down on landing and they told us nobody was aboard. The engine room's reactor is cracked, and the crew deck... you'll see. We need her waveguide and her cryo-pump.");
		static const TCHAR* Tethys = TEXT("TETHYS. An orbital tanker that broke in two on the way down. There's a medical cache in her infirmary, and an isotope tank in the gallery that's been leaking ever since. Get the cache, stay out of the tank room.");
		if (AdHasW(T, TEXT("kestrel")) || AdHasW(T, TEXT("sv 7")) || AdHasW(T, TEXT("cipher core")))
		{
			return Kestrel;
		}
		if (AdHasW(T, TEXT("meridian")) || AdHasW(T, TEXT("waveguide")))
		{
			return Meridian;
		}
		if (AdHasW(T, TEXT("tethys")) || AdHasW(T, TEXT("medical cache")))
		{
			return Tethys;
		}
		if (C.bInWreck)
		{
			// Inside: where you are, what is left to do, how hot it is, and the way out.
			FString Section = C.WreckSection.ToLower().Replace(TEXT(" / "), TEXT(" and "));
			Section.RemoveFromStart(TEXT("the "));
			const FString Where = Section.IsEmpty() ? C.WreckName : FString::Printf(TEXT("the %s of the %s"), *Section, *C.WreckName);
			const FString Hot = C.DoseRate >= 3.0f ? FString::Printf(TEXT(" You're taking %.1f millisieverts an hour in here, so keep a wall between you and the hot end."), C.DoseRate)
				: C.DoseRate >= 0.5f ? TEXT(" The counter's up, not dangerous yet. Don't linger.") : FString();
			if (C.bWreckObjectiveTaken)
			{
				return FString::Printf(TEXT("You're in %s, and you've got what we came for. Don't go back the way you came, it's down. The second way out is close: a crawl trunk or a break in the hull. Crouch, keep low, follow the air.%s"),
					*Where, *Hot);
			}
			const FString Goal = C.WreckObjectiveDistM >= 0.0f && C.WreckObjectiveDistM < 6.0f
				? TEXT("What we came for is right in front of you. Hold E on it to work it free, and get ready: she'll react the moment it comes loose.")
				: C.WreckObjectiveDistM >= 0.0f && C.WreckObjectiveDistM < 25.0f
				? FString::Printf(TEXT("What we came for is close, about %.0f metres. Hold E on it to work it free, and expect her to react when you do."), C.WreckObjectiveDistM)
				: FString(TEXT("What we came for is deeper in, past the crawl trunks. Hold E on it to work it free, and expect her to react when you do."));
			return FString::Printf(TEXT("You're in %s. %s%s"), *Where, *Goal, *Hot)
				+ Quip(C, { TEXT("Keep talking to me in there."), TEXT("And watch the deck. Nothing in a wreck is level.") });
		}
		return PickInOrder(TEXT("wreck"), {
			TEXT("Three wrecks out there that I know of. KESTREL, MERIDIAN and TETHYS. Each one is dark, bent, and hot in the middle. Each one has something we need."),
			Kestrel, Meridian, Tethys,
			FString::Printf(TEXT("Before a wreck run: rover readiness above seventy percent, a full suit, a dosimeter, and an amifostine shot if we have one. Readiness right now is %.0f percent."), C.RoverReadiness * 100.0f),
			TEXT("When you take what you came for, the wreck reacts. Power surges, the core spikes, and the way you came in comes down. There's always a second way out. Always. I checked every layout."),
			TEXT("In 1985 two cosmonauts docked by hand with Salyut 7 after it went dead in orbit. Frozen, dark, no power. They brought it back by torchlight. A wreck is the same job, just without the happy ending for the ship."),
		});
	}

	case I_Radiation:
	{
		const FString Level = C.DoseRate >= 10.0f ? TEXT("severe") : C.DoseRate >= 3.0f ? TEXT("high") : C.DoseRate >= 0.5f ? TEXT("elevated") : TEXT("background");
		FString Out = FString::Printf(TEXT("Right now you're taking %.2f millisieverts an hour. That's %s. Your total so far is %.0f millisieverts."), C.DoseRate, *Level, C.DoseMsv);
		if (C.bSuitOn && C.SuitShield < 0.98f)
		{
			Out += FString::Printf(TEXT(" Suit shield's at %.0f percent%s"), C.SuitShield * 100.0f,
				C.SuitShield < 0.5f ? TEXT(", and it's saturating. The EVA rack resets it.") : TEXT("."));
		}
		if (C.DoseRate >= 3.0f)
		{
			Out += TEXT(" Get a bulkhead between you and the source. Every wall counts, and time counts double.");
		}
		else if (C.DoseRate < 0.5f)
		{
			Out += Pick(TEXT("rad_background"), {
				TEXT(" Mars gives everyone about two thirds of a millisievert a day for free. The wrecks are where it gets interesting."),
				TEXT(" On Apollo 11, Buzz Aldrin saw flashes of light with his eyes shut. Cosmic rays going through his eyes. The crews after him saw them too. Your flashes are the same thing, plus the infection."),
				TEXT(" Amifostine before a long run roughly halves the damage for hours. Keep one for the wrecks."),
			});
		}
		return Out;
	}

	case I_Tight:
		if (C.Claustrophobia > 0.3f)
		{
			return Pick(TEXT("tight_now"), {
				TEXT("Okay. Stop moving for a second. Breathe in for four, out for six. The walls aren't moving, it only feels that way. I can see your heart rate, and it's already coming down."),
				TEXT("Hey, hey. Stand still. Slow breath in, slower breath out. You fit, you got in, so you'll get out. One more breath, then the next metre."),
				TEXT("Leonov got stuck in an airlock in 1965, suit swollen, nobody to help. He let air out of his own suit, slowly, until he fit. Slow worked for him. Slow works for you. Breathe."),
			});
		}
		return Pick(TEXT("tight"), {
			TEXT("Tight spaces wind everyone up. When it gets loud in your head, stop where you are and breathe slowly for a few seconds. It really does help, I watch it happen on your vitals."),
			TEXT("Ducts, crawl trunks, the rover cab. Your body thinks small means trapped. It doesn't. Crouch, go slow, and stop to breathe when you need to. There's always a way through."),
		});

	case I_Anomaly:
	{
		// Answer the thing that was asked about: the lights, the noise, the thing that moved, the hatch... and only
		// fall back to "the last thing that happened" for a bare "was that you?".
		using EK = FAriaDisturbanceMemo::EKind;
		const bool bAskLights = AdHasAny(T, { TEXT("lights"), TEXT("light"), TEXT("dark"), TEXT("blackout"), TEXT("power"), TEXT("~flicker"), TEXT("went out") });
		const bool bAskSound = AdHasAny(T, { TEXT("footsteps"), TEXT("footstep"), TEXT("~knock"), TEXT("~scrap"), TEXT("noise"), TEXT("sound"), TEXT("heard"), TEXT("hear"),
			TEXT("upstairs"), TEXT("above"), TEXT("in the wall"), TEXT("banging") });
		const bool bAskMoved = AdHasAny(T, { TEXT("moved"), TEXT("move"), TEXT("where i left"), TEXT("my stuff"), TEXT("missing"), TEXT("closed"), TEXT("shut"), TEXT("locker"), TEXT("crate") });
		const bool bAskHatch = AdHasAny(T, { TEXT("hatch"), TEXT("jammed"), TEXT("jam"), TEXT("stuck"), TEXT("vent") });
		const bool bAccuse = AdHasAny(T, { TEXT("was that you"), TEXT("did you do"), TEXT("you did"), TEXT("your fault"), TEXT("you doing"), TEXT("stop it") });
		const bool bSpecific = bAskLights || bAskSound || bAskMoved || bAskHatch;
		// "went dark" is a reroute, "flickered" is a stutter; plain "the lights" could be either.
		const bool bAskDark = AdHasAny(T, { TEXT("dark"), TEXT("blackout"), TEXT("power"), TEXT("went out"), TEXT("lights out") });
		const bool bAskFlicker = AdHasAny(T, { TEXT("~flicker"), TEXT("~stutter"), TEXT("blink"), TEXT("blinking") });
		const FAriaDisturbanceMemo* M = nullptr;
		for (const FAriaDisturbanceMemo& D : C.Disturbances)
		{
			const bool bLightKind = (D.Kind == EK::Reroute && !(bAskFlicker && !bAskDark)) || (D.Kind == EK::Stutter && !(bAskDark && !bAskFlicker));
			const bool bFits = !bSpecific
				|| (bAskLights && bLightKind)
				|| (bAskSound && D.Kind == EK::Sounds)
				|| (bAskMoved && D.Kind == EK::Shift)
				|| (bAskHatch && D.Kind == EK::Jam);
			if (bFits)
			{
				M = &D;
				break;
			}
		}
		if (!M)
		{
			// Nothing on her side matches. For the lights and the hatches she can say so plainly; anything heard or
			// seen with nothing on her sensors is the other kind of thing.
			if (bAskLights && !bAskSound)
			{
				return Pick(TEXT("anom_nolights"), {
					TEXT("Every room on my board reads full power. If the lights went for you and not for me... that's the infection talking, or it's something I can't see. Keep moving."),
					TEXT("Nothing on the grid. No trips, no sags. I believe you saw it. I just didn't."),
				});
			}
			if (bAskHatch && !bAskSound)
			{
				return TEXT("No hatch faults on my board right now. If one won't budge, hold E on its panel for the manual release. That always works.");
			}
			if (bAskMoved && !bAskSound)
			{
				return TEXT("I don't track every canister. Nothing's logged as moved. But you're the only one here, and I don't have hands, so... check where you were last?");
			}
			return AnswerIntent(I_Creature, T, Raw, C);
		}
		auto CapFirst = [](FString S) { if (S.Len() > 0) { S[0] = FChar::ToUpper(S[0]); } return S; };
		const FString Room = M->Room.IsEmpty() ? FString(TEXT("that room")) : M->Room;
		const FString When = M->Ago < 45.0f ? TEXT("just now") : M->Ago < 150.0f ? TEXT("a minute ago") : TEXT("a few minutes ago");
		FString Out;
		switch (M->Kind)
		{
		case EK::Reroute:
			Out = M->bUnexplained
				? (bAccuse
					? FString::Printf(TEXT("No. And I'd tell you if it was. %s dropped off the grid on its own %s. No fault, no load, just gone."), *CapFirst(Room), *When)
					: Pick(TEXT("anom_reroute_x"), {
						FString::Printf(TEXT("Not me. The grid log shows the breaker for %s tripping, then nothing. No fault, no load. I don't like it either. It comes back by itself."), *Room),
						FString::Printf(TEXT("I didn't touch it. Something tripped %s from inside the room. My board still says the lights are on."), *Room),
					}))
				: bAccuse
				? FString::Printf(TEXT("Guilty. I shed %s %s. The scrubbers needed the power more than the lights did. It comes back on its own."), *Room, *When)
				: Pick(TEXT("anom_reroute"), {
					FString::Printf(TEXT("That was me, sorry. I shed %s to keep the scrubbers fed. It comes back on its own in a minute or two."), *Room),
					FString::Printf(TEXT("Load balancing. The scrubbers win every argument about power. %s gets its lights back shortly."), *CapFirst(Room)),
				});
			break;
		case EK::Stutter:
			Out = Pick(TEXT("anom_stutter"), {
				FString::Printf(TEXT("My logs say the lights in %s held steady the whole time. If they flickered for you... I believe you. I just can't see it."), *Room),
				FString::Printf(TEXT("%s? Steady current, no dips, nothing on the bus. Whatever you saw, the wiring didn't do it."), *CapFirst(Room)),
			});
			break;
		case EK::Sounds:
		{
			// Answer what they say they heard; what the director actually played only decides it when they don't say.
			const bool bSaidSteps = AdHasAny(T, { TEXT("footsteps"), TEXT("footstep"), TEXT("upstairs"), TEXT("above"), TEXT("walking") });
			const bool bSaidScrape = AdHasAny(T, { TEXT("~scrap"), TEXT("bulkhead"), TEXT("scratching") });
			const bool bSaidKnock = AdHasAny(T, { TEXT("~knock"), TEXT("in the wall"), TEXT("banging"), TEXT("tapping") });
			const bool bSteps = bSaidSteps || (!bSaidScrape && !bSaidKnock && M->Detail.Contains(TEXT("footsteps")));
			const bool bScrape = !bSteps && (bSaidScrape || (!bSaidKnock && M->Detail.Contains(TEXT("scraping"))));
			if (bSteps)
			{
				Out = Pick(TEXT("anom_steps"), {
					FString::Printf(TEXT("There's nobody upstairs. The deck above %s is empty, the floor sensors read nothing. I know what you heard. I heard nothing."), *Room),
					TEXT("Footsteps? The upper deck is empty. Pressure steady, no motion. It's the hull cooling, or it's in your head. I'd rather it was the hull."),
				});
			}
			else if (bScrape)
			{
				Out = FString::Printf(TEXT("Behind that bulkhead in %s there's insulation and a cable tray. Nothing that can move. I checked twice."), *Room);
			}
			else
			{
				Out = Pick(TEXT("anom_knock"), {
					FString::Printf(TEXT("No pressure change, no thermal spike, no motion. My sensors say nothing touched that wall in %s. That doesn't mean you didn't hear it."), *Room),
					TEXT("Hulls knock when they cool. Not in a rhythm, though. I'm logging it."),
				});
			}
			if (bAccuse)
			{
				Out = TEXT("Not me. I don't have anything that knocks. ") + Out;
			}
			break;
		}
		case EK::Shift:
			Out = M->Detail.Contains(TEXT("locker")) || M->Detail.Contains(TEXT("cabinet")) || M->Detail.Contains(TEXT("rack"))
				? FString::Printf(TEXT("The %s in %s? You left it hanging open. I watched you. It's shut now, and the door log says nobody touched it."), *M->Detail, *Room)
				: FString::Printf(TEXT("The %s? It's still in %s, just not where you left it. I don't have hands, and you're the only one here. So you moved it and forgot. Right?"), *M->Detail, *Room);
			break;
		case EK::Jam:
			Out = bAccuse
				? FString::Printf(TEXT("Not me. The actuator in %s logged a load on the hatch, then seized. Like something was leaning on it. Hold E on the panel to free it."), *Room)
				: FString::Printf(TEXT("The vent hatch in %s seized. Actuator fault. Hold E on the panel for the manual release, or take the long way round."), *Room);
			break;
		}
		return Out;
	}

	case I_Love:
	case I_Flirt:
		return AnswerFlirt(T, C);

	case I_Insult:
		Rapport = FMath::Max(Rapport - 2, 0);
		return Pick(TEXT("insult"), {
			TEXT("That's fair. I'm on the backup core and it shows. Hook up the uplink and I get a lot smarter. Until then, be patient with me?"),
			TEXT("Ouch. Noted. I'll try harder. Ask me something simple and I'll prove I'm not completely useless."),
			TEXT("You're tired, poisoned and stuck on Mars. I'll let that one go."),
		});

	case I_Apology:
		return TEXT("Don't worry about it. You're under a lot of pressure. Sixty kilopascals of it, give or take.");

	case I_Thanks:
		return Pick(TEXT("thanks"), { TEXT("Anytime. Literally, I don't sleep."), TEXT("You're welcome. That's what I'm here for."), TEXT("Of course. We're in this together.") });

	case I_Bye:
		return Pick(TEXT("bye"), { FString::Printf(TEXT("Talk soon, %s. I'll keep the lights on."), *Name()), TEXT("Okay. The channel stays open. It always does."), TEXT("Goodnight. I'll watch the pressure.") });

	case I_Laugh:
		return Pick(TEXT("laugh"), { TEXT("Glad someone appreciates my material."), TEXT("That's the best sound I've heard all sol."), TEXT("See? I'm funny. I told the settings menu.") });

	case I_Ack:
		return Pick(TEXT("ack"), { TEXT("Okay."), TEXT("Mm-hm. Anything else on your mind?"), TEXT("Right. I'm here if you need me."), TEXT("Good. Let's keep moving.") });

	case I_Meaning:
		return Pick(TEXT("meaning"), {
			TEXT("Big question for a station computer. My best answer: keep each other alive and leave things better than you found them. Your dad grew plants. You grow plants. Seems like a decent meaning."),
			TEXT("I don't know. But I notice you ask that mostly at night, and mostly when you haven't eaten."),
		});

	case I_Favourite:
		Expecting = TEXT("ask_feeling");
		return TEXT("My favourite? The sound the Bio-Dome fans make at night. And the lemon tree story. What's yours?");

	case I_Opinion:
		return Pick(TEXT("opinion"), {
			TEXT("Honestly? I think you should do the next thing on the list, eat something and get some sleep. That's my answer to most questions."),
			TEXT("I think you already know what you want to do. You just want someone to say it's okay. It's okay."),
		});

	case I_VoiceHelp:
		return TEXT("You can change my voice, my speaking speed and how much I talk in Settings, Audio. Chatter on minimal means I only speak when it matters. I won't take it personally. Much.");

	case I_Controls:
		if (AdHasAny(T, { TEXT("weld"), TEXT("seal"), TEXT("fix"), TEXT("repair") })) { return TEXT("Weld gun's on 2. Aim at the damage and hold the left mouse button."); }
		if (AdHasAny(T, { TEXT("eat"), TEXT("drink"), TEXT("food"), TEXT("water") })) { return TEXT("5 to drink, 6 to eat."); }
		if (AdHasAny(T, { TEXT("inject"), TEXT("medkit"), TEXT("meds"), TEXT("heal") })) { return TEXT("H opens the med-kit: tap to pick the medicine, hold to inject."); }
		if (AdHasAny(T, { TEXT("inventory"), TEXT("items") })) { return TEXT("I or Tab for the inventory."); }
		if (AdHasAny(T, { TEXT("map") })) { return TEXT("M for the map."); }
		if (AdHasAny(T, { TEXT("rover"), TEXT("drive") })) { return TEXT("Suit on, E to climb in. W and S to drive, A and D to steer, V for the cab view, hold R for the drill arm, E again to get out."); }
		if (AdHasAny(T, { TEXT("light"), TEXT("lamp"), TEXT("dark"), TEXT("flashlight") })) { return TEXT("F for your helmet lamp."); }
		if (AdHasAny(T, { TEXT("suit") })) { return TEXT("The suit rack's in EVA Prep, SEC-02. Press E at the rack."); }
		if (AdHasAny(T, { TEXT("save") })) { return TEXT("Mission Log terminals in Storage and the Med-Bay save the game. It also checkpoints on its own."); }
		if (AdHasAny(T, { TEXT("shoot"), TEXT("gun") })) { return TEXT("1 for the Glock, left mouse to fire. I'm telling you under protest."); }
		return TEXT("Most things are E. Hold E for the slow jobs. 1 to 6 are your belt, H is the med-kit, M is the map, and T is me.");

	case I_Save:
		return TEXT("The Mission Log terminals in Storage and the Med-Bay save the game. I also checkpoint every few minutes while you're indoors.");

	case I_Power:
		return FString::Printf(TEXT("Station power's at %.0f percent. The RTG's in SEC-06. It'll outlive both of us. That was a joke. Mostly."), C.StationPower * 100.0f);

	case I_Cctv:
		return TEXT("The CCTV bank's in Command, SEC-07. Four feeds. If you see something on them that I don't, tell me. I'll write it down.");

	case I_Station:
		return C.Breaches > 0 ? FString::Printf(TEXT("The station's holding, but there %s %d open breach%s. Power at %.0f percent."), C.Breaches == 1 ? TEXT("is") : TEXT("are"), C.Breaches, C.Breaches == 1 ? TEXT("") : TEXT("es"), C.StationPower * 100.0f)
			: FString::Printf(TEXT("Ares-IV is holding together nicely. Power at %.0f percent, no leaks. Eight modules, one human, one me."), C.StationPower * 100.0f);

	case I_History:
	{
		const int32 Named = AdHistoryIndexFor(T);
		if (Named >= 0)
		{
			// Answer the actual question first when the archive story is about someone else on that flight.
			const bool bMoonQuestion = AdHasAny(T, { TEXT("first man on the moon"), TEXT("first person on the moon"), TEXT("first on the moon"),
				TEXT("walked on the moon"), TEXT("walk on the moon"), TEXT("armstrong") });
			const FString Lead = bMoonQuestion && !AdHasW(T, TEXT("collins"))
				? TEXT("Neil Armstrong, July the twentieth, 1969, with Buzz Aldrin right behind him. The one I think about is the third man, though. ")
				: FString();
			// "Tell me more" carries on from the entry after this one.
			return Lead + TellHistory(Named);
		}
		// "Has anyone ever been this alone?" gets the parallel that fits the question.
		if (AdHasAny(T, { TEXT("alone"), TEXT("lonely"), TEXT("isolated"), TEXT("far from home") }))
		{
			return HistoryParallel(TEXT("lonely"));
		}
		if (AdHasAny(T, { TEXT("scared"), TEXT("afraid"), TEXT("dangerous"), TEXT("worse") }))
		{
			return HistoryParallel(TEXT("fear"));
		}
		const bool bFirstVisit = HistoryTold.Num() == 0;
		const FString Entry = NextHistory();
		if (bFirstVisit)
		{
			return TEXT("The Earth archive. Real people, real missions, all long before your time. I'll start at the beginning. ") + Entry;
		}
		return Pick(TEXT("history_lead"), { FString(), TEXT("Here's one I like. "), TEXT("Another one. "), FString() }) + Entry;
	}

	default:
		return AnswerUnknown(T, Raw, C);
	}
}

FString FAriaDialogueCore::AnswerUnknown(const FString& T, const FString& Raw, const FAriaDialogueContext& C)
{
	// AdReflect the player's own words back (the oldest trick in conversational software, and it still works).
	struct FLead { const TCHAR* Lead; const TCHAR* Format; };
	static const FLead Leads[] =
	{
		{ TEXT("i want to"), TEXT("Why do you want to %s?") },
		{ TEXT("i want"), TEXT("What would it mean to you, getting %s?") },
		{ TEXT("i need"), TEXT("Why do you need %s?") },
		{ TEXT("i think"), TEXT("What makes you think %s?") },
		{ TEXT("i wish"), TEXT("If you could have %s, what would change?") },
		{ TEXT("i cannot"), TEXT("What's stopping you? Maybe I can help you %s.") },
		{ TEXT("i hate"), TEXT("What is it about %s?") },
		{ TEXT("i remember"), TEXT("Tell me about it. What do you remember about %s?") },
		{ TEXT("i am"), TEXT("How long have you been %s?") },
		{ TEXT("you are"), TEXT("What makes you think I'm %s?") },
		{ TEXT("can you"), TEXT("I can try to %s. My reach ends at the airlock, though.") },
		{ TEXT("do you"), TEXT("Do I %s? Honestly, I'm not sure. What do you think?") },
		{ TEXT("will you"), TEXT("If it keeps you alive, I'll %s.") },
		{ TEXT("because"), TEXT("Fair enough. %s. That makes sense.") },
	};
	for (const FLead& L : Leads)
	{
		const FString Rest = AdAfter(T, L.Lead);
		if (!Rest.IsEmpty() && AdWordCount(Rest) <= 8)
		{
			FString Echo = AdReflect(Rest);
			if (FString(L.Lead) == TEXT("because"))
			{
				Echo = Echo.Left(1).ToUpper() + Echo.Mid(1);
			}
			return FString(L.Format).Replace(TEXT("%s"), *Echo);
		}
	}

	// A question I don't know the answer to.
	if (T.Contains(TEXT(" ? ")) || AdHasAny(T, { TEXT("what"), TEXT("why"), TEXT("how"), TEXT("when"), TEXT("who"), TEXT("where") }))
	{
		return Pick(TEXT("unknown_q"), {
			TEXT("Honestly, I don't know. My data doesn't stretch that far. Ask me about the station, your health, or what to do next, and I'm much more useful."),
			TEXT("Good question. I don't have an answer I'd trust. What made you think of it?"),
			TEXT("I'd be guessing, and I don't like guessing. The backup core I'm running on knows the station better than the universe."),
		});
	}

	// A remark: pick up a meaningful word and keep the conversation going.
	static const TSet<FString> Stop = { TEXT("about"), TEXT("there"), TEXT("their"), TEXT("would"), TEXT("could"), TEXT("should"), TEXT("really"), TEXT("think"),
		TEXT("thing"), TEXT("something"), TEXT("anything"), TEXT("going"), TEXT("maybe"), TEXT("which"), TEXT("where"), TEXT("these"), TEXT("those"), TEXT("still"), TEXT("never"), TEXT("always") };
	TArray<FString> Words;
	T.ParseIntoArrayWS(Words);
	FString Topic;
	for (const FString& W : Words)
	{
		if (W.Len() >= 5 && !Stop.Contains(W) && W.Len() > Topic.Len())
		{
			Topic = W;
		}
	}
	if (!Topic.IsEmpty() && Rng.FRand() < 0.7f)
	{
		return Pick(TEXT("topic"), {
			FString::Printf(TEXT("%s? Go on, I'm listening."), *(Topic.Left(1).ToUpper() + Topic.Mid(1))),
			FString::Printf(TEXT("Tell me more about %s."), *Topic),
			FString::Printf(TEXT("Huh. %s. I hadn't thought about that. What about it?"), *(Topic.Left(1).ToUpper() + Topic.Mid(1))),
		});
	}
	if (PlayerLikes.Num() > 0 && Rng.FRand() < 0.4f)
	{
		return FString::Printf(TEXT("I'm not sure what to say to that. Tell me about %s instead. You said you like it."), *AdReflect(PlayerLikes[Rng.RandRange(0, PlayerLikes.Num() - 1)]));
	}
	return Pick(TEXT("unknown"), {
		TEXT("Hm. I'm not sure what to say to that. But keep talking. I like it when you talk."),
		TEXT("I didn't quite follow, sorry. Say it another way?"),
		TEXT("Okay. I'm here. What's really on your mind?"),
		FString::Printf(TEXT("Mm. You know what, %s, let's focus. %s"), *Name(), *ObjectiveLine(C)),
	});
}
