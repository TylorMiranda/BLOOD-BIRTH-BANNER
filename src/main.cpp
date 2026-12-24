#include "Commands.h"
#include "Data.h"
#include "Storage.h"

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, { .logName = "BloodBirthBanner" });

	REX::INFO("Blood, Birth, & Banner, runtime {}", REL::Module::get().version().string());

	// Storage works even if the option files are broken, so an existing identity is never lost.
	BBB::Data::Load();
	BBB::Storage::Register();
	if (BBB::Data::TestCommands()) {
		BBB::Commands::Register();
	}
	return true;
}
