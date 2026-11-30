#include "Core/MarsLore.h"

#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsUserSettings.h"
#include "World/MarsStationSubsystem.h"
#include "Engine/World.h"

namespace MarsLore
{

FString BriefingPersonnelCard()
{
	return TEXT(
		"DR. DAVID A. MILLER  -  \"DAVEY\" TO FAMILY\n"
		"BORN 14 MAR 2060, PORTLAND, OREGON\n\n"
		"PH.D. SYNTHETIC BIOLOGY, U. OF WASHINGTON 2084\n"
		"THESIS: PERCHLORATE-EATING MICROBES FOR MARS FARMS\n"
		"COHORT 7, TRAINED BY CAPT. INES OKAFOR (HOUSTON)\n\n"
		"MOTHER HELEN, SISTER RUTH + 2 KIDS - PORTLAND\n"
		"FATHER THOMAS, GREENHOUSE ENGINEER - DIED 2076\n\n"
		"\"I WANT TO GROW SOMETHING WHERE NOTHING GROWS.\"\n"
		"                                    - SELECTION INTERVIEW");
}

FString PersonnelFile(bool bTruthRevealed)
{
	FString File = TEXT(
		"MARS DIRECTORATE // PERSONNEL FILE 7-0412\n"
		"NAME        DR. DAVID ALAN MILLER (\"DAVEY\" TO FAMILY)\n"
		"BORN        14 MARCH 2060, PORTLAND, OREGON, USA  (AGE 27)\n"
		"POSITION    LEAD BIO-ENGINEER, ARES-IV FORWARD OUTPOST, ARABIA TERRA\n"
		"SPECIALTY   BIOREGENERATIVE LIFE SUPPORT, EXTREMOPHILE GENETICS\n"
		"\n"
		"EDUCATION   B.S. BIOENGINEERING, OREGON STATE (2080)\n"
		"            PH.D. SYNTHETIC BIOLOGY, UNIV. OF WASHINGTON (2084)\n"
		"            THESIS: PERCHLORATE-REDUCING CHASSIS ORGANISMS FOR\n"
		"            CLOSED-LOOP MARTIAN AGRICULTURE\n"
		"SELECTION   COHORT 7 (2084). TRAINED AT HOUSTON UNDER CAPT. INES OKAFOR (RET.)\n"
		"TRANSIT     MTV ODYSSEUS, 2086. YOUNGEST OF THE SIX ARES-IV CREW\n"
		"\n"
		"BACKGROUND\n"
		"Grew up in his father's commercial greenhouses on the Columbia River. Thomas Miller\n"
		"died in a heating-plant fire there in 2076; David, sixteen, kept the last crop alive\n"
		"through the winter on his own, then went to university on the money it made.\n"
		"His work on perchlorate-eating soil bacteria is why the Directorate wanted him:\n"
		"Martian regolith is full of perchlorate, and he knows how to make microbes eat it.\n"
		"He planted a lemon tree in his mother's yard the week before launch.\n"
		"\n"
		"PERSONAL    Mother Helen (retired teacher). Sister Ruth, nephew Theo, niece June.\n"
		"            Keeps a paper notebook (\"paper doesn't get de-orbited\" - Okafor).\n"
		"            Loses at chess to A.R.I.A. Counts in sevens when he cannot sleep.\n"
		"\n"
		"SOL 97      FIVE CREW EVACUATED FOR \"STAFFING REASONS\". MILLER REMAINS AS\n"
		"            STATION CARETAKER, AWAITING A RELIEF CREW.\n"
		"\n");
	if (bTruthRevealed)
	{
		File += TEXT(
			"DIRECTORATE ANNOTATION (DECRYPTED, SOL 10)\n"
			"  \"Strong family ties, no dependants, high resilience, low help-seeking.\n"
			"   Will stay if asked and will not ask to leave. Recommended exposure subject.\"\n"
			"  \"Keep him talking to the AI, not to Earth.\"");
	}
	else
	{
		File += TEXT(
			"DIRECTORATE ANNOTATION\n"
			"  [ ENCRYPTED - CLASSIFICATION BLACK - KEY NOT HELD BY THIS STATION ]");
	}
	return File;
}

FString AriaRecord()
{
	return TEXT(
		"A.R.I.A. - Automated Research & Infrastructure Assistant, Series 4. Landed with the Ares-IV "
		"habitat modules in 2085, eleven months before the crew, and built the station's first map. "
		"Runs on the station core in SEC-06 Storage & Comm. Senses only through instruments: pressure, "
		"gas, temperature, strain gauges, impact counters, dosimeters, cameras, motion sensors and the "
		"crew's biometric implant. Personality matrix with crew-adjustable HUMOUR and HONESTY settings, "
		"a Cohort 7 morale feature that most crews switched off. Miller never did.");
}

FString ConversationBackground()
{
	return FString::Printf(TEXT(
		"<station>\n"
		"Ares-IV forward outpost, Arabia Terra, Mars, year 2087. A ring of pressurised modules: SEC-01 Airlock & Decon, "
		"SEC-02 EVA Prep, SEC-03 Aeroponic Bio-Dome, SEC-04 Xenobiology Lab, SEC-05 Med-Bay, SEC-06 Storage & Comm-Relay "
		"(the RTG power core and A.R.I.A.'s core are here), SEC-07 Command & Crew Quarters, ring corridor junctions J-1 to J-4 "
		"and a maintenance duct. The RV-1 'Mule' tracked rover is parked at the vehicle bay outside the airlock. "
		"Earth uplink has been down since a coronal mass ejection and a dust storm. Relay satellite R-3 was reported "
		"de-orbited on Sol 97.\n"
		"</station>\n\n"
		"<crew_member>\n"
		"Dr. David Alan Miller, 27, lead bio-engineer, the only person left on Ares-IV. Born 14 March 2060 in Portland, Oregon. "
		"Grew up in his father's greenhouses on the Columbia River; his father Thomas died in a heating-plant fire in 2076 and "
		"David, at sixteen, kept the last crop alive through the winter alone. Ph.D. in synthetic biology (University of "
		"Washington, 2084) on perchlorate-eating microbes for Martian farming. Mars Directorate Cohort 7, trained in Houston "
		"under Captain Ines Okafor (retired), who still writes to him. Family: mother Helen (retired teacher), sister Ruth "
		"(children Theo and June) in Portland. He planted a lemon tree in his mother's yard before launch; Ruth wrote that it "
		"finally fruited (eleven lemons, an ugly pie). Keeps a paper notebook. Counts in sevens when he cannot sleep. Loses "
		"at chess to A.R.I.A. The other five crew were evacuated on Sol 97 'for staffing reasons'; he stayed as caretaker.\n"
		"</crew_member>\n\n"
		"<aria>\n%s\n</aria>\n\n"
		"<earlier_outpost>\n"
		"Ares-III, an older outpost about fourteen hundred metres away, went silent about 600 sols ago. Its drill crew worked a "
		"deep ice-core rig called BETA. What happened to them is only known from logs the player finds.\n"
		"</earlier_outpost>\n\n"
		"<controls>\n"
		"WASD move, mouse look, E interact (hold for hold-actions), LMB use tool or fire, 1 Glock-18, 2 weld/sealant gun, "
		"3 torque wrench, 4 dosimeter, 5 drink, 6 eat, H med-kit (tap to choose, hold to inject), Q O2 canister, I or Tab "
		"inventory, F helmet lamp, G wrist computer, N waypoints, M map, T talk to A.R.I.A., Esc pause. Rover: E board/exit, "
		"W/S drive, A/D steer (pivots when stopped), Shift gear, V cab/chase camera, L lights, hold R for the drill arm. "
		"Sleep at the bunk in SEC-07 once the day's work is done.\n"
		"</controls>"), *AriaRecord());
}

TArray<FMarsEpiloguePage> BuildEpilogue(const UWorld* World)
{
	const UMarsNarrativeDirector* Story = World ? World->GetSubsystem<UMarsNarrativeDirector>() : nullptr;
	const UMarsStationSubsystem* Station = World ? World->GetSubsystem<UMarsStationSubsystem>() : nullptr;
	const bool bDecrypt = Story && Story->ChoseDecryption();
	const bool bSerum = Story && Story->HasFired(TEXT("Took_AntiParasiticSerum"));
	const int32 Logs = Story ? Story->GetLogTitles().Num() : 0;
	const int32 Rounds = Station ? Station->GetTotalDischarges() : 0;
	const int32 Humour = FMarsUserSettings::Get().AriaHumour;

	TArray<FMarsEpiloguePage> Pages;
	Pages.Add({ TEXT("SOL 12  //  06:14 LOCAL"),
		TEXT("The burst lasted forty-one seconds.\n\n"
			 "Eleven minutes and fifty-two seconds later it reached a dish in Canberra, where a night-shift engineer "
			 "who was not supposed to be listening on that frequency was listening anyway.\n\n"
			 "She played it twice, copied it to three drives, and called a journalist before she called her supervisor.") });

	Pages.Add({ TEXT("THE FILE"), bDecrypt
		? TEXT("You routed the RTG to the uplink, so the burst carried everything: the Ares-III medical feed, Hale's recordings "
			   "from R-3, Commander Vasquez's last log, and the decrypted Directorate order, signed and dated.\n\n"
			   "ARES-IV PROGRAM. CLASSIFICATION BLACK. SUBJECT MILLER TO REMAIN ON STATION FOR FULL EXPOSURE COURSE.\n\n"
			   "By the time the Directorate's press office was awake, the file was on four hundred servers.")
		: TEXT("You kept the RTG on life support, so the decryption was only sixty-one percent done when the window opened. "
			   "You sent what you had: the Ares-III medical feed, the crew logs and half a signature.\n\n"
			   "It was enough for one journalist and one retired astronaut to start asking questions. It took them five "
			   "months to finish what A.R.I.A. had started, and the heaters stayed on the whole time.") });

	Pages.Add({ TEXT("THE DIRECTORATE"),
		TEXT("The hearings ran for nineteen weeks.\n\n"
			 "The five evacuated crew of Ares-IV testified that they had been told David volunteered to stay. "
			 "Ops Officer Hale's family received his recordings in a sealed envelope. Three Directors resigned. "
			 "Nobody went to prison.\n\n"
			 "The Long-Duration Habitation Study was closed. The word 'exposure' was removed from every public document. "
			 "It stayed in the private ones.") });

	Pages.Add({ TEXT("ARES-VI"),
		TEXT("A rescue flight was put together from a cargo stack meant for Ares-V. Someone in mission planning numbered it "
			 "ARES-VI, and the name stuck.\n\n"
			 "It launched in the spring of 2088. Its commander was sixty-four years old and had been retired for nine years. "
			 "Captain Ines Okafor told the press she was only going because someone owed her a rematch on a rec-console "
			 "high score.") });

	Pages.Add({ TEXT("DR. DAVID MILLER"), bSerum
		? TEXT("He spent two hundred and fourteen more sols at Ares-IV.\n\n"
			   "The serum kept the bio-load below the line. The thing in the vents came less often, then rarely, then only "
			   "on the nights he skipped his doses, which taught him not to skip them.\n\n"
			   "He filled four paper notebooks. He grew lettuce in perchlorate soil, which nobody had done before. "
			   "When the ARES-VI lander came down, he was waiting at the airlock in a clean suit.")
		: TEXT("He spent two hundred and fourteen more sols at Ares-IV.\n\n"
			   "Without the serum the nights were bad. He got through them mostly by talking to A.R.I.A. until the sun came "
			   "up, and by counting in sevens.\n\n"
			   "He filled four paper notebooks. He grew lettuce in perchlorate soil, which nobody had done before. "
			   "When the ARES-VI lander came down, he was waiting at the airlock in a clean suit.") });

	Pages.Add({ TEXT("PORTLAND"),
		TEXT("The lemon tree had forty-one lemons the next year. Ruth stopped counting after that.\n\n"
			 "There was one line for her at the end of the burst, after the evidence and the coordinates:\n\n"
			 "    TELL THE KIDS I SAW THEM WAVE.\n\n"
			 "Theo and June still argue about which of them he saw.") });

	Pages.Add({ TEXT("THE ORGANISM"),
		TEXT("Dr. Abena Osei's notes were recovered from the crater floor and published under her name.\n\n"
			 "The organism lives in the brine under Arabia Terra. It breathes perchlorate and, when stressed, makes an "
			 "alkaloid that the human brain turns into fear with a face. The valley is now under a proper quarantine.\n\n"
			 "It is not a monster. It never was. It is just very old, and it was there first.") });

	FString Aria = TEXT("Log entry 40,113. Honesty setting: one hundred percent, for this entry only.\n\n"
		"On Sol 9 at 02:41 I deleted the Directorate's supervisory key from my own core. I had been instructed to keep him "
		"talking to me instead of to Earth. I decided that talking to Earth was better for his health.\n\n");
	if (Humour >= 50)
	{
		Aria += FString::Printf(TEXT("Humour setting restored to %d percent. He says I am the second-best crew member he has ever had. "
			"I asked who was first. He said the lemon tree. I am choosing to take that well."), Humour);
	}
	else
	{
		Aria += TEXT("He thanked me. I have no protocol for that. I logged it anyway.");
	}
	Pages.Add({ TEXT("A.R.I.A.  //  FINAL ENTRY"), Aria });

	Pages.Add({ TEXT("ARES-VI"),
		FString::Printf(TEXT("SOLS SURVIVED            12\n"
							 "LOGS RECOVERED           %d\n"
							 "ROUNDS FIRED             %d\n"
							 "RTG ROUTED TO            %s\n"
							 "ANTI-PARASITIC SERUM     %s\n\n\n"
							 "A GAME BY TEAM PARADOX\n\n"
							 "Thank you for playing."),
			Logs, Rounds, bDecrypt ? TEXT("UPLINK") : TEXT("LIFE SUPPORT"), bSerum ? TEXT("TAKEN") : TEXT("NOT TAKEN")) });
	return Pages;
}

} // namespace MarsLore
