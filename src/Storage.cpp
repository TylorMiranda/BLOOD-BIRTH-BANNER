#include "Storage.h"

#include "Data.h"

namespace BBB::Storage
{
	namespace
	{
		constexpr std::uint32_t kPluginID = 'BBBN';
		constexpr std::uint32_t kIdentity = 'IDEN';
		constexpr std::uint32_t kMaxSize = 64 * 1024;

		std::mutex          lock;
		Core::IdentityStore store;

		void OnRevert(SKSE::SerializationInterface*)
		{
			std::scoped_lock guard{ lock };
			store.Reset();
		}

		void OnSave(SKSE::SerializationInterface* a_save)
		{
			std::scoped_lock guard{ lock };
			const auto       record = store.Save();
			if (!record) {
				return;
			}
			if (!a_save->WriteRecord(kIdentity, record->version, record->data.data(), static_cast<std::uint32_t>(record->data.size()))) {
				REX::ERROR("The identity could not be written to the save");
			}
		}

		void OnLoad(SKSE::SerializationInterface* a_save)
		{
			std::scoped_lock guard{ lock };
			std::uint32_t    type = 0;
			std::uint32_t    version = 0;
			std::uint32_t    length = 0;
			while (a_save->GetNextRecordInfo(type, version, length)) {
				if (type != kIdentity) {
					REX::WARN("Skipped an unknown save record");
					continue;
				}
				if (length > kMaxSize) {
					REX::ERROR("The saved identity is {} bytes, which cannot be right. Ignored.", length);
					continue;
				}
				Core::IdentityStore::Record record{ version, std::vector<std::uint8_t>(length) };
				if (a_save->ReadRecordData(record.data.data(), length) != length) {
					REX::ERROR("The saved identity is cut short");
				}
				if (store.Load(std::move(record))) {
					REX::INFO("Identity loaded");
				} else {
					REX::ERROR("The saved identity (format {}) cannot be read. It is kept in the save as is.", version);
				}
			}
		}
	}

	void Register()
	{
		const auto* save = SKSE::GetSerializationInterface();
		save->SetUniqueID(kPluginID);
		save->SetRevertCallback(OnRevert);
		save->SetSaveCallback(OnSave);
		save->SetLoadCallback(OnLoad);
	}

	std::vector<Core::Problem> Confirm(const Core::Choices& a_choices)
	{
		const auto       race = PlayerRace();
		std::scoped_lock guard{ lock };
		return store.Confirm(Data::Options(), a_choices, race);
	}

	std::optional<Core::Identity> Get()
	{
		std::scoped_lock guard{ lock };
		return store.Get();
	}

	bool IsUnreadable()
	{
		std::scoped_lock guard{ lock };
		return store.IsUnreadable();
	}

	std::string PlayerRace()
	{
		const auto* player = RE::PlayerCharacter::GetSingleton();
		const auto* race = player ? player->GetRace() : nullptr;
		const auto* editorID = race ? race->GetFormEditorID() : nullptr;
		return editorID ? editorID : "";
	}
}
