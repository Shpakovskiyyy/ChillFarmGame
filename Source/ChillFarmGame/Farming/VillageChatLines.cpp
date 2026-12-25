#include "VillageChat.h"

#define LOCTEXT_NAMESPACE "VillageChatLines"


// What villagers say to each other, and what they call out to the farmer. FVillageChatLine tells what a line can ask
// for; the fields go in its order. Keep both texts short: they stand over a head for a few seconds.
namespace VillageChat
{
	TConstArrayView<FVillageChatLine> GetLines()
	{
		static const FVillageChatLine Lines[] = {
			// Anybody, any day.
			{ .Id = TEXT("AnyBread"), .Text = LOCTEXT("AnyBread", "Is that fresh bread I smell?"), .Reply = LOCTEXT("AnyBreadReply", "That is my lunch you smell") },
			{ .Id = TEXT("AnySleep"), .Text = LOCTEXT("AnySleep", "Did you sleep?"), .Reply = LOCTEXT("AnySleepReply", "Until the rooster had other ideas") },
			{ .Id = TEXT("AnyWell"), .Text = LOCTEXT("AnyWell", "The well water is colder than yesterday"), .Reply = LOCTEXT("AnyWellReply", "You say that every day") },
			{ .Id = TEXT("AnyThird"), .Text = LOCTEXT("AnyThird", "Have you seen {Third} today?"), .Reply = LOCTEXT("AnyThirdReply", "Heard, yes. Seen, no") },
			{ .Id = TEXT("AnyRoof"), .Text = LOCTEXT("AnyRoof", "Your roof is losing a tile"), .Reply = LOCTEXT("AnyRoofReply", "So that is what hit the bucket") },
			{ .Id = TEXT("AnyHat"), .Text = LOCTEXT("AnyHat", "Is that a new hat?"), .Reply = LOCTEXT("AnyHatReply", "It is an old hat. I washed it") },
			{ .Id = TEXT("AnyKnee"), .Text = LOCTEXT("AnyKnee", "My knee says the weather will turn"), .Reply = LOCTEXT("AnyKneeReply", "Your knee said that last week") },
			{ .Id = TEXT("AnyFarmer"), .Text = LOCTEXT("AnyFarmer", "The farmer is up before all of us"), .Reply = LOCTEXT("AnyFarmerReply", "Somebody has to wake the rooster") },
			{ .Id = TEXT("AnyKey"), .Text = LOCTEXT("AnyKey", "I have lost my key again"), .Reply = LOCTEXT("AnyKeyReply", "Then try your other pocket. Again") },
			{ .Id = TEXT("AnyCat"), .Text = LOCTEXT("AnyCat", "That grey cat has moved in with me"), .Reply = LOCTEXT("AnyCatReply", "With me too. It eats twice, then") },
			{ .Id = TEXT("AnySoup"), .Text = LOCTEXT("AnySoup", "What are you cooking tonight?"), .Reply = LOCTEXT("AnySoupReply", "Whatever is left. It has no name yet") },
			{ .Id = TEXT("AnyRoad"), .Text = LOCTEXT("AnyRoad", "Somebody should mend that road"), .Reply = LOCTEXT("AnyRoadReply", "Somebody always should") },

			// What they are to each other.
			{ .Id = TEXT("FriendOld"), .Text = LOCTEXT("FriendOld", "Remember when we fell into the pond?"), .Reply = LOCTEXT("FriendOldReply", "You fell. I was pulled"), .Tie = EVillagerTie::OldFriends },
			{ .Id = TEXT("FriendTea"), .Text = LOCTEXT("FriendTea", "Tea at mine later?"), .Reply = LOCTEXT("FriendTeaReply", "Only if you let me win at cards"), .Tie = EVillagerTie::OldFriends },
			{ .Id = TEXT("FriendQuiet"), .Text = LOCTEXT("FriendQuiet", "You are quiet today"), .Reply = LOCTEXT("FriendQuietReply", "With you I can be"), .Tie = EVillagerTie::OldFriends },
			{ .Id = TEXT("FriendCoat"), .Text = LOCTEXT("FriendCoat", "You still wear that coat"), .Reply = LOCTEXT("FriendCoatReply", "You gave it to me. I will wear it out"), .Tie = EVillagerTie::OldFriends },
			{ .Id = TEXT("FriendLaugh"), .Text = LOCTEXT("FriendLaugh", "Do the voice. Do {Third}"), .Reply = LOCTEXT("FriendLaughReply", "Not here! They might be right behind us"), .Tie = EVillagerTie::OldFriends },
			{ .Id = TEXT("RivalLook"), .Text = LOCTEXT("RivalLook", "{Other}"), .Reply = LOCTEXT("RivalLookReply", "{Me}"), .Tie = EVillagerTie::Rivals },
			{ .Id = TEXT("RivalStill"), .Text = LOCTEXT("RivalStill", "Still here, then"), .Reply = LOCTEXT("RivalStillReply", "Where else? You would miss me"), .Tie = EVillagerTie::Rivals },
			{ .Id = TEXT("RivalWay"), .Text = LOCTEXT("RivalWay", "You are standing in my way"), .Reply = LOCTEXT("RivalWayReply", "It is a wide square. Walk around"), .Tie = EVillagerTie::Rivals },
			{ .Id = TEXT("RivalPrice"), .Text = LOCTEXT("RivalPrice", "I hear business is slow"), .Reply = LOCTEXT("RivalPriceReply", "You hear a lot for someone so busy"), .Tie = EVillagerTie::Rivals },
			{ .Id = TEXT("RivalGood"), .Text = LOCTEXT("RivalGood", "Good day"), .Reply = LOCTEXT("RivalGoodReply", "We will see about that"), .Tie = EVillagerTie::Rivals },
			{ .Id = TEXT("CousinAunt"), .Text = LOCTEXT("CousinAunt", "Aunt sends her love, and a jar of something"), .Reply = LOCTEXT("CousinAuntReply", "Do not open the jar"), .Tie = EVillagerTie::Cousins },
			{ .Id = TEXT("CousinNose"), .Text = LOCTEXT("CousinNose", "You look more like grandfather every year"), .Reply = LOCTEXT("CousinNoseReply", "Thank you. Wait, which one?"), .Tie = EVillagerTie::Cousins },
			{ .Id = TEXT("CousinVisit"), .Text = LOCTEXT("CousinVisit", "You never come by any more"), .Reply = LOCTEXT("CousinVisitReply", "I came by yesterday. You were asleep"), .Tie = EVillagerTie::Cousins },
			{ .Id = TEXT("NeighbourFence"), .Text = LOCTEXT("NeighbourFence", "Your hens were in my garden"), .Reply = LOCTEXT("NeighbourFenceReply", "They speak highly of it"), .Tie = EVillagerTie::Neighbours },
			{ .Id = TEXT("NeighbourLadder"), .Text = LOCTEXT("NeighbourLadder", "May I borrow your ladder?"), .Reply = LOCTEXT("NeighbourLadderReply", "When I get my bucket back"), .Tie = EVillagerTie::Neighbours },
			{ .Id = TEXT("NeighbourLight"), .Text = LOCTEXT("NeighbourLight", "Your light was on late"), .Reply = LOCTEXT("NeighbourLightReply", "So was yours, or you would not know"), .Tie = EVillagerTie::Neighbours },

			// What happened to a third one (VillageHappenings).
			{ .Id = TEXT("NewsHat"), .Text = LOCTEXT("NewsHat", "I hear {First}'s hat went for a walk"), .Reply = LOCTEXT("NewsHatReply", "And {First} after it. It was the better walk"), .Topic = { .Happening = TEXT("RunawayHat") } },
			{ .Id = TEXT("NewsPurse"), .Text = LOCTEXT("NewsPurse", "The farmer gave {First} the purse back"), .Reply = LOCTEXT("NewsPurseReply", "With the coins in it? Well, well"), .Topic = { .Happening = TEXT("DroppedPurse"), .Ending = TEXT("Returned") } },
			{ .Id = TEXT("NewsPurseKept"), .Text = LOCTEXT("NewsPurseKept", "{First} still has not found that purse"), .Reply = LOCTEXT("NewsPurseKeptReply", "It will be in the other coat. It always is"), .Topic = { .Happening = TEXT("DroppedPurse"), .Ending = TEXT("Kept") } },
			{ .Id = TEXT("NewsSettle"), .Text = LOCTEXT("NewsSettle", "Are {First} and {Second} talking again?"), .Reply = LOCTEXT("NewsSettleReply", "Without a break. That is the trouble"), .Topic = { .Happening = TEXT("SettleThis") } },
			{ .Id = TEXT("NewsWell"), .Text = LOCTEXT("NewsWell", "What was it they saw in the well?"), .Reply = LOCTEXT("NewsWellReply", "I did not ask. I said I saw it too"), .Topic = { .Happening = TEXT("WellStare") } },
			{ .Id = TEXT("NewsRace"), .Text = LOCTEXT("NewsRace", "{First} raced the farmer to the well"), .Reply = LOCTEXT("NewsRaceReply", "And nobody fell in? Good"), .Topic = { .Happening = TEXT("Race") } },
			{ .Id = TEXT("NewsHic"), .Text = LOCTEXT("NewsHic", "{First} had the hiccups all through the village"), .Reply = LOCTEXT("NewsHicReply", "I heard. I thought it was a new kind of bird"), .Topic = { .Happening = TEXT("Hiccups") } },
			{ .Id = TEXT("NewsClap"), .Text = LOCTEXT("NewsClap", "Why was everybody clapping the other day?"), .Reply = LOCTEXT("NewsClapReply", "For {First}. I clapped first and asked later"), .Topic = { .Happening = TEXT("Applause") } },
			{ .Id = TEXT("NewsRumour"), .Text = LOCTEXT("NewsRumour", "You know what they say about the farmer"), .Reply = LOCTEXT("NewsRumourReply", "I do. I think I began it"), .Topic = { .Happening = TEXT("Rumour") } },

			// Who they are.
			{ .Id = TEXT("ShyBegin"), .Text = LOCTEXT("ShyBegin", "Um. Nice day"), .Reply = LOCTEXT("ShyBeginReply", "It is! You should say so more often"), .Trait = EVillagerTrait::Shy },
			{ .Id = TEXT("ShyReply"), .Text = LOCTEXT("ShyReply", "You should come to the square more"), .Reply = LOCTEXT("ShyReplyReply", "I am here now. That counts"), .ReplyTrait = EVillagerTrait::Shy },
			{ .Id = TEXT("GossipBegin"), .Text = LOCTEXT("GossipBegin", "You did not hear this from me"), .Reply = LOCTEXT("GossipBeginReply", "I always hear it from you"), .Trait = EVillagerTrait::Gossip },
			{ .Id = TEXT("GossipThird"), .Text = LOCTEXT("GossipThird", "Guess what {Third} bought"), .Reply = LOCTEXT("GossipThirdReply", "I would rather ask {Third}"), .Trait = EVillagerTrait::Gossip },
			{ .Id = TEXT("GossipShy"), .Text = LOCTEXT("GossipShy", "So? Any news?"), .Reply = LOCTEXT("GossipShyReply", "No. And if there were, you would tell everyone"), .Trait = EVillagerTrait::Gossip, .ReplyTrait = EVillagerTrait::Shy },
			{ .Id = TEXT("GossipBoth"), .Text = LOCTEXT("GossipBoth", "You go first"), .Reply = LOCTEXT("GossipBothReply", "No, you. Mine is better"), .Trait = EVillagerTrait::Gossip, .ReplyTrait = EVillagerTrait::Gossip },
			{ .Id = TEXT("GrumpyBegin"), .Text = LOCTEXT("GrumpyBegin", "Too many people here"), .Reply = LOCTEXT("GrumpyBeginReply", "There are two of us"), .Trait = EVillagerTrait::Grumpy },
			{ .Id = TEXT("GrumpyReply"), .Text = LOCTEXT("GrumpyReply", "Smile, it costs nothing"), .Reply = LOCTEXT("GrumpyReplyReply", "That is how they get you"), .ReplyTrait = EVillagerTrait::Grumpy },
			{ .Id = TEXT("GrumpyBoth"), .Text = LOCTEXT("GrumpyBoth", "Hm"), .Reply = LOCTEXT("GrumpyBothReply", "Hm"), .Trait = EVillagerTrait::Grumpy, .ReplyTrait = EVillagerTrait::Grumpy },
			{ .Id = TEXT("CheerfulBegin"), .Text = LOCTEXT("CheerfulBegin", "What a morning! What a day! What a bucket!"), .Reply = LOCTEXT("CheerfulBeginReply", "How do you do that every day?"), .Trait = EVillagerTrait::Cheerful },
			{ .Id = TEXT("CheerfulGrumpy"), .Text = LOCTEXT("CheerfulGrumpy", "Sing with me!"), .Reply = LOCTEXT("CheerfulGrumpyReply", "I will pay you not to"), .Trait = EVillagerTrait::Cheerful, .ReplyTrait = EVillagerTrait::Grumpy },
			{ .Id = TEXT("ProudBegin"), .Text = LOCTEXT("ProudBegin", "Notice anything about me?"), .Reply = LOCTEXT("ProudBeginReply", "Is it the boots? Say it is the boots"), .Trait = EVillagerTrait::Proud },
			{ .Id = TEXT("ProudReply"), .Text = LOCTEXT("ProudReply", "Nice work on that door"), .Reply = LOCTEXT("ProudReplyReply", "Nice? It is the best door in the valley"), .ReplyTrait = EVillagerTrait::Proud },
			{ .Id = TEXT("OmenBegin"), .Text = LOCTEXT("OmenBegin", "Three crows on the roof this morning"), .Reply = LOCTEXT("OmenBeginReply", "I counted four. Is that better?"), .Trait = EVillagerTrait::Superstitious },
			{ .Id = TEXT("OmenReply"), .Text = LOCTEXT("OmenReply", "I broke a cup today"), .Reply = LOCTEXT("OmenReplyReply", "Quick, throw salt. Not at me!"), .ReplyTrait = EVillagerTrait::Superstitious },
			{ .Id = TEXT("SailorTale"), .Text = LOCTEXT("SailorTale", "Out at sea we had waves as high as this house"), .Reply = LOCTEXT("SailorTaleReply", "Last week it was as high as a tree"), .Past = EVillagerPast::Sailor },
			{ .Id = TEXT("MinerTale"), .Text = LOCTEXT("MinerTale", "Underground there is no weather at all"), .Reply = LOCTEXT("MinerTaleReply", "And no soup, I suppose"), .Past = EVillagerPast::Miner },
			{ .Id = TEXT("PerformerTale"), .Text = LOCTEXT("PerformerTale", "I once made four hundred people cry"), .Reply = LOCTEXT("PerformerTaleReply", "With the singing or the prices?"), .Past = EVillagerPast::Performer },
			{ .Id = TEXT("ClockTale"), .Text = LOCTEXT("ClockTale", "Your clock runs two minutes late"), .Reply = LOCTEXT("ClockTaleReply", "And I get there all the same"), .Past = EVillagerPast::Clockmaker },
			{ .Id = TEXT("ShepherdTale"), .Text = LOCTEXT("ShepherdTale", "I can still count sheep in my sleep"), .Reply = LOCTEXT("ShepherdTaleReply", "Is that not what everybody does?"), .Past = EVillagerPast::Shepherd },
			{ .Id = TEXT("CookTale"), .Text = LOCTEXT("CookTale", "Too much salt. I could smell it from here"), .Reply = LOCTEXT("CookTaleReply", "You are not getting any, then"), .Past = EVillagerPast::Cook },
			{ .Id = TEXT("FiddleWant"), .Text = LOCTEXT("FiddleWant", "I practised the fiddle last night"), .Reply = LOCTEXT("FiddleWantReply", "So that was not the cat"), .Want = EVillagerWant::LearnFiddle },
			{ .Id = TEXT("BookWant"), .Text = LOCTEXT("BookWant", "I finished a page of my book"), .Reply = LOCTEXT("BookWantReply", "The same page as last month?"), .Want = EVillagerWant::WriteBook },
			{ .Id = TEXT("OrchardWant"), .Text = LOCTEXT("OrchardWant", "An apple tree would do well right there"), .Reply = LOCTEXT("OrchardWantReply", "That is my front door"), .Want = EVillagerWant::PlantOrchard },
			{ .Id = TEXT("SeaWant"), .Text = LOCTEXT("SeaWant", "Do you think the river goes all the way to the sea?"), .Reply = LOCTEXT("SeaWantReply", "Ask it. It never stops talking"), .Want = EVillagerWant::SeeSea },
			{ .Id = TEXT("FairWant"), .Text = LOCTEXT("FairWant", "This year I win the fair"), .Reply = LOCTEXT("FairWantReply", "You had better hide that from {Third}"), .Want = EVillagerWant::WinFair },

			// The time, the sky and the season.
			{ .Id = TEXT("MorningAny"), .Text = LOCTEXT("MorningAny", "Up already?"), .Reply = LOCTEXT("MorningAnyReply", "No. I am walking in my sleep"), .Event = EVillagerEvent::Morning },
			{ .Id = TEXT("MorningWork"), .Text = LOCTEXT("MorningWork", "Is it time to open yet?"), .Reply = LOCTEXT("MorningWorkReply", "It is time for a second breakfast"), .Event = EVillagerEvent::Morning },
			{ .Id = TEXT("EveningAny"), .Text = LOCTEXT("EveningAny", "Another day done"), .Reply = LOCTEXT("EveningAnyReply", "And nobody got lost. I call that a good one"), .Event = EVillagerEvent::Evening },
			{ .Id = TEXT("EveningStars"), .Text = LOCTEXT("EveningStars", "Look, the first star"), .Reply = LOCTEXT("EveningStarsReply", "That is a lantern. But a nice one"), .Event = EVillagerEvent::Evening },
			{ .Id = TEXT("EveningFeet"), .Text = LOCTEXT("EveningFeet", "My feet are done for today"), .Reply = LOCTEXT("EveningFeetReply", "Mine too. Shall we race home?"), .Event = EVillagerEvent::Evening },
			{ .Id = TEXT("RainRoof"), .Text = LOCTEXT("RainRoof", "Is it raining in at yours?"), .Reply = LOCTEXT("RainRoofReply", "Only over the bed"), .Sky = EVillagerSky::Rain },
			{ .Id = TEXT("RainDuck"), .Text = LOCTEXT("RainDuck", "Good weather for ducks"), .Reply = LOCTEXT("RainDuckReply", "And for the farmer. Nobody asks us"), .Sky = EVillagerSky::Rain },
			{ .Id = TEXT("StormGo"), .Text = LOCTEXT("StormGo", "Did you hear that thunder?"), .Reply = LOCTEXT("StormGoReply", "I am going in. You should too"), .Sky = EVillagerSky::Storm },
			{ .Id = TEXT("SnowBoots"), .Text = LOCTEXT("SnowBoots", "Snow in my boots again"), .Reply = LOCTEXT("SnowBootsReply", "Try tying them"), .Sky = EVillagerSky::Snow },
			{ .Id = TEXT("SpringMud"), .Text = LOCTEXT("SpringMud", "Mud, mud and more mud"), .Reply = LOCTEXT("SpringMudReply", "Flowers too, if you look up"), .Season = EFarmSeason::Spring },
			{ .Id = TEXT("SpringBird"), .Text = LOCTEXT("SpringBird", "The swallows are back"), .Reply = LOCTEXT("SpringBirdReply", "Then I must clear out my shed"), .Season = EFarmSeason::Spring },
			{ .Id = TEXT("SummerHot"), .Text = LOCTEXT("SummerHot", "Too hot to work"), .Reply = LOCTEXT("SummerHotReply", "You said it was too cold in winter"), .Season = EFarmSeason::Summer },
			{ .Id = TEXT("SummerNight"), .Text = LOCTEXT("SummerNight", "These evenings could go on for ever"), .Reply = LOCTEXT("SummerNightReply", "They nearly do"), .Season = EFarmSeason::Summer },
			{ .Id = TEXT("AutumnLeaves"), .Text = LOCTEXT("AutumnLeaves", "I swept the leaves this morning"), .Reply = LOCTEXT("AutumnLeavesReply", "And I see the tree has noticed"), .Season = EFarmSeason::Autumn },
			{ .Id = TEXT("AutumnWood"), .Text = LOCTEXT("AutumnWood", "Is your firewood in?"), .Reply = LOCTEXT("AutumnWoodReply", "Most of it. The rest is still a tree"), .Season = EFarmSeason::Autumn },
			{ .Id = TEXT("WinterCold"), .Text = LOCTEXT("WinterCold", "My water froze in the jug"), .Reply = LOCTEXT("WinterColdReply", "Mine froze in the kettle"), .Season = EFarmSeason::Winter },
			{ .Id = TEXT("WinterLong"), .Text = LOCTEXT("WinterLong", "How long until spring?"), .Reply = LOCTEXT("WinterLongReply", "You asked yesterday. One day less"), .Season = EFarmSeason::Winter },

			// What goes on in the village.
			{ .Id = TEXT("FestivalTonight"), .Text = LOCTEXT("FestivalTonight", "{Festival}! Are you coming tonight?"), .Reply = LOCTEXT("FestivalTonightReply", "I have been ready since breakfast"), .Event = EVillagerEvent::FestivalToday },
			{ .Id = TEXT("FestivalDance"), .Text = LOCTEXT("FestivalDance", "Will you dance at the {Festival}?"), .Reply = LOCTEXT("FestivalDanceReply", "If nobody watches"), .Event = EVillagerEvent::FestivalToday },
			{ .Id = TEXT("FestivalSoonBake"), .Text = LOCTEXT("FestivalSoonBake", "{Days} {Days}|plural(one=day,other=days) to the {Festival}"), .Reply = LOCTEXT("FestivalSoonBakeReply", "And I have not even started baking"), .Event = EVillagerEvent::FestivalSoon },
			{ .Id = TEXT("BirthdayTalk"), .Text = LOCTEXT("BirthdayTalk", "It is the birthday of {Birthday} today"), .Reply = LOCTEXT("BirthdayTalkReply", "I know. Act as if you forgot"), .Event = EVillagerEvent::OtherBirthday },
			{ .Id = TEXT("BirthdayMe"), .Text = LOCTEXT("BirthdayMe", "Do you know what day it is?"), .Reply = LOCTEXT("BirthdayMeReply", "Happy birthday, {Me}! As if I could forget"), .Event = EVillagerEvent::OwnBirthday },
			{ .Id = TEXT("CropCart"), .Text = LOCTEXT("CropCart", "Did you see the {Crop} on the cart?"), .Reply = LOCTEXT("CropCartReply", "The farmer knows what they are doing"), .Event = EVillagerEvent::SoldCrop },
			{ .Id = TEXT("CropPrice"), .Text = LOCTEXT("CropPrice", "That {Crop} sold well, I hear"), .Reply = LOCTEXT("CropPriceReply", "Then the farmer can buy the next round"), .Event = EVillagerEvent::SoldCrop },

			// What the farmer did.
			{ .Id = TEXT("GiftOther"), .Text = LOCTEXT("GiftOther", "The farmer gave {About} a present. {Thing}!"), .Reply = LOCTEXT("GiftOtherReply", "And what did we get?"), .Deed = EVillageDeed::GoodGift },
			{ .Id = TEXT("GiftOtherKind"), .Text = LOCTEXT("GiftOtherKind", "{About} got {Thing} from the farmer"), .Reply = LOCTEXT("GiftOtherKindReply", "That is kind. {About} needed a good day"), .Deed = EVillageDeed::GoodGift },
			{ .Id = TEXT("GiftMine"), .Text = LOCTEXT("GiftMine", "Look what the farmer brought me. {Thing}!"), .Reply = LOCTEXT("GiftMineReply", "You have shown me twice"), .Deed = EVillageDeed::GoodGift, .bOwnDeed = true },
			{ .Id = TEXT("GiftBad"), .Text = LOCTEXT("GiftBad", "The farmer gave {About}... {Thing}"), .Reply = LOCTEXT("GiftBadReply", "No! And {About} had to say thank you?"), .Deed = EVillageDeed::BadGift },
			{ .Id = TEXT("GiftBadMine"), .Text = LOCTEXT("GiftBadMine", "What would you do with {Thing}?"), .Reply = LOCTEXT("GiftBadMineReply", "Is that what the farmer gave you? Oh dear"), .Deed = EVillageDeed::BadGift, .bOwnDeed = true },
			{ .Id = TEXT("GiftBirthday"), .Text = LOCTEXT("GiftBirthday", "The farmer remembered the birthday of {About}"), .Reply = LOCTEXT("GiftBirthdayReply", "More than I can say for some of us"), .Deed = EVillageDeed::BirthdayGift },
			{ .Id = TEXT("OrderOther"), .Text = LOCTEXT("OrderOther", "{About} got the {Thing} from the board"), .Reply = LOCTEXT("OrderOtherReply", "So people do read that board"), .Deed = EVillageDeed::Order },
			{ .Id = TEXT("OrderMine"), .Text = LOCTEXT("OrderMine", "The farmer found me the {Thing}"), .Reply = LOCTEXT("OrderMineReply", "I must put up a note as well"), .Deed = EVillageDeed::Order, .bOwnDeed = true },
			{ .Id = TEXT("DonationTalk"), .Text = LOCTEXT("DonationTalk", "The farmer put money in the village box"), .Reply = LOCTEXT("DonationTalkReply", "Good. The road could use it"), .Deed = EVillageDeed::Donation },
			{ .Id = TEXT("PrizeTalk"), .Text = LOCTEXT("PrizeTalk", "The farmer won at the draw!"), .Reply = LOCTEXT("PrizeTalkReply", "And I had three numbers wrong. Again"), .Deed = EVillageDeed::Prize },

			// Called out to the farmer. No reply: that is what makes it a call.
			{ .Id = TEXT("CallHello"), .Text = LOCTEXT("CallHello", "Hello there!") },
			{ .Id = TEXT("CallFarmer"), .Text = LOCTEXT("CallFarmer", "Ah, the farmer!") },
			{ .Id = TEXT("CallNod"), .Text = LOCTEXT("CallNod", "Good to see you") },
			{ .Id = TEXT("CallField"), .Text = LOCTEXT("CallField", "How are the fields?"), .MinHearts = 1 },
			{ .Id = TEXT("CallFriend"), .Text = LOCTEXT("CallFriend", "There you are! I was hoping you would come"), .MinHearts = 3 },
			{ .Id = TEXT("CallFriendSit"), .Text = LOCTEXT("CallFriendSit", "Stay a while, will you?"), .MinHearts = 3 },
			{ .Id = TEXT("CallBest"), .Text = LOCTEXT("CallBest", "My favourite farmer!"), .MinHearts = 5 },
			{ .Id = TEXT("CallShy"), .Text = LOCTEXT("CallShy", "Oh. Hello"), .Trait = EVillagerTrait::Shy },
			{ .Id = TEXT("CallShyFriend"), .Text = LOCTEXT("CallShyFriend", "I saved you a spot"), .Trait = EVillagerTrait::Shy, .MinHearts = 2 },
			{ .Id = TEXT("CallGossip"), .Text = LOCTEXT("CallGossip", "Come here, I have news"), .Trait = EVillagerTrait::Gossip },
			{ .Id = TEXT("CallGrumpy"), .Text = LOCTEXT("CallGrumpy", "You again"), .Trait = EVillagerTrait::Grumpy },
			{ .Id = TEXT("CallGrumpyFriend"), .Text = LOCTEXT("CallGrumpyFriend", "You again. Good"), .Trait = EVillagerTrait::Grumpy, .MinHearts = 2 },
			{ .Id = TEXT("CallCheerful"), .Text = LOCTEXT("CallCheerful", "Look who it is! Hello, hello!"), .Trait = EVillagerTrait::Cheerful },
			{ .Id = TEXT("CallProud"), .Text = LOCTEXT("CallProud", "You may admire the boots"), .Trait = EVillagerTrait::Proud },
			{ .Id = TEXT("CallOmen"), .Text = LOCTEXT("CallOmen", "You came from the left. That is lucky"), .Trait = EVillagerTrait::Superstitious },
			{ .Id = TEXT("CallMorning"), .Text = LOCTEXT("CallMorning", "Good morning!"), .Event = EVillagerEvent::Morning },
			{ .Id = TEXT("CallEvening"), .Text = LOCTEXT("CallEvening", "Good evening! Done for today?"), .Event = EVillagerEvent::Evening },
			{ .Id = TEXT("CallNew"), .Text = LOCTEXT("CallNew", "You must be the new farmer!"), .Event = EVillagerEvent::FirstMeeting },
			{ .Id = TEXT("CallAway"), .Text = LOCTEXT("CallAway", "You are back!"), .Event = EVillagerEvent::LongAway },
			{ .Id = TEXT("CallTired"), .Text = LOCTEXT("CallTired", "You look ready to drop. Sit down!"), .Event = EVillagerEvent::FarmerTired },
			{ .Id = TEXT("CallGift"), .Text = LOCTEXT("CallGift", "I still have your gift!"), .Event = EVillagerEvent::GiftLately },
			{ .Id = TEXT("CallFestival"), .Text = LOCTEXT("CallFestival", "Happy {Festival}!"), .Event = EVillagerEvent::FestivalToday },
			{ .Id = TEXT("CallBirthday"), .Text = LOCTEXT("CallBirthday", "Guess whose birthday it is!"), .Event = EVillagerEvent::OwnBirthday },
			{ .Id = TEXT("CallCrop"), .Text = LOCTEXT("CallCrop", "Fine {Crop} you sold!"), .Event = EVillagerEvent::SoldCrop },
			{ .Id = TEXT("CallRain"), .Text = LOCTEXT("CallRain", "Get in out of the rain!"), .Sky = EVillagerSky::Rain },
			{ .Id = TEXT("CallStorm"), .Text = LOCTEXT("CallStorm", "Go home, there is a storm!"), .Sky = EVillagerSky::Storm },
			{ .Id = TEXT("CallSnow"), .Text = LOCTEXT("CallSnow", "Mind the ice!"), .Sky = EVillagerSky::Snow },
		};
		return Lines;
	}
}

#undef LOCTEXT_NAMESPACE
