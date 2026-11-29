/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#pragma once

#include "../../lib/GameLibrary.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/scripting/ScriptHandler.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace damageCalculatorTest
{
inline std::vector<ScriptTypeDescription> scriptRoster(const ScriptHandler & scripts)
{
	std::vector<ScriptTypeDescription> result;
	// ScriptHandler registers a dense vector; its public lookup rejects the first absent ID.
	for(int32_t id = 0; ; ++id)
	{
		try { result.push_back(scripts.getById(ScriptID(id))); }
		catch(const std::out_of_range &) { return result; }
	}
}

inline JsonNode descriptor(const ScriptTypeDescription & script)
{
	if(script.kind == ScriptKind::INVALID) throw std::runtime_error("Invalid fixture script kind");
	JsonNode result;
	result["script"].String() = script.sourcePath;
	result["implements"].String() = script.kind == ScriptKind::DAMAGE_CALCULATOR ? "damageCalculator"
		: script.kind == ScriptKind::COMBAT_EVENT ? "combatEvent" : "spellEffect";
	result["priority"].Integer() = script.priority;
	result["schema"] = script.parametersSchema;
	for(const auto & [scope, path] : script.patches)
	{
		JsonNode patch;
		patch.String() = path;
		patch.setModScope(scope);
		result["patches"].Vector().push_back(std::move(patch));
	}
	for(const auto & field : script.stringRegistrations)
		result["stringRegistrations"].Vector().emplace_back(field);
	if(!script.descriptionTextID.empty())
	{
		result["description"].String() = LIBRARY->generaltexth->translateString(TextIdentifier(script.descriptionTextID));
		result["description"].setModScope(script.modScope);
	}
	return result;
}

class CalculatorFactory final : public IScriptFactory
{
	const ScriptHandler & original;
	const std::vector<ScriptTypeDescription> & roster;
	std::shared_ptr<IDamageCalculatorScript> calculator;
	const ScriptTypeDescription & find(const std::string & id) const
	{
		const auto row = std::ranges::find(roster, id, &ScriptTypeDescription::scriptId);
		if(row == roster.end()) throw std::runtime_error("Unknown fixture script: " + id);
		return *row;
	}
public:
	CalculatorFactory(const ScriptHandler & original, const std::vector<ScriptTypeDescription> & roster,
		std::shared_ptr<IDamageCalculatorScript> calculator)
		: original(original), roster(roster), calculator(std::move(calculator)) {}
	void initialize(const ScriptTypeDescription &) override {} // Original instances are already initialized.
	std::shared_ptr<IDamageCalculatorScript> createDamageCalculatorScript(const std::string & id) const override
	{
		const auto & row = find(id);
		return row.damageCalculatorScript.get() == original.getDamageCalculator() ? calculator : row.damageCalculatorScript;
	}
	std::shared_ptr<ICombatEventScript> createCombatEventScript(const std::string & id) const override
	{
		return find(id).combatEventScript;
	}
	std::shared_ptr<spells::effects::Effect> createSpellEffect(const std::string & id) const override
	{
		const auto & row = find(id);
		return original.createSpellEffect(ScriptID(static_cast<int32_t>(&row - roster.data())));
	}
};

inline void expectDescriptor(const ScriptTypeDescription & actual, const ScriptTypeDescription & original,
	const std::shared_ptr<IDamageCalculatorScript> & calculator, const IDamageCalculatorScript * active)
{
	EXPECT_EQ(actual.identifier, original.identifier);
	EXPECT_EQ(actual.modScope, original.modScope);
	EXPECT_EQ(actual.scriptId, original.scriptId);
	EXPECT_EQ(actual.sourcePath, original.sourcePath);
	EXPECT_EQ(actual.kind, original.kind);
	EXPECT_EQ(actual.patches, original.patches);
	EXPECT_EQ(actual.parametersSchema, original.parametersSchema);
	EXPECT_EQ(actual.stringRegistrations, original.stringRegistrations);
	EXPECT_EQ(actual.descriptionTextID, original.descriptionTextID);
	EXPECT_EQ(actual.priority, original.priority);
	EXPECT_EQ(actual.combatEventScript, original.combatEventScript);
	EXPECT_EQ(actual.damageCalculatorScript,
		original.damageCalculatorScript && original.damageCalculatorScript.get() == active ? calculator : original.damageCalculatorScript);
	if(original.kind == ScriptKind::COMBAT_EVENT) EXPECT_NE(actual.combatEventScript, nullptr);
}

inline std::vector<std::byte> localizationSnapshot(CGeneralTextHandler & texts)
{
	CMemorySerializer memory;
	texts.serialize(memory.oser);
	return memory.extractBuffer();
}

class ScopedTextStore
{
	GameLibrary & library;
	std::unique_ptr<CGeneralTextHandler> original;
public:
	explicit ScopedTextStore(GameLibrary & library) : library(library)
	{
		auto isolated = std::make_unique<CGeneralTextHandler>();
		static_cast<TextLocalizationContainer &>(*isolated) = static_cast<const TextLocalizationContainer &>(*library.generaltexth);
		original = std::move(library.generaltexth);
		library.generaltexth = std::move(isolated);
	}
	~ScopedTextStore() { library.generaltexth = std::move(original); }
	ScopedTextStore(const ScopedTextStore &) = delete;
	ScopedTextStore & operator=(const ScopedTextStore &) = delete;
};

/// Serial test scope: retain native script IDs, schemas and event instances while replacing only damage.
class ScopedCalculatorRegistry
{
	GameLibrary * library = LIBRARY;
	std::vector<ScriptTypeDescription> roster;
	std::unique_ptr<CIdentifierStorage> identifiers;
	std::unique_ptr<ScriptHandler> scripts;
public:
	ScopedCalculatorRegistry() : roster(scriptRoster(*library->scriptTypeHandler))
	{
		auto isolatedIdentifiers = std::make_unique<CIdentifierStorage>(*library->identifiersHandler);
		auto isolatedScripts = std::make_unique<ScriptHandler>();
		identifiers = std::move(library->identifiersHandler);
		scripts = std::move(library->scriptTypeHandler);
		library->identifiersHandler = std::move(isolatedIdentifiers);
		library->scriptTypeHandler = std::move(isolatedScripts);
	}
	~ScopedCalculatorRegistry()
	{
		library->scriptTypeHandler = std::move(scripts);
		library->identifiersHandler = std::move(identifiers);
	}
	ScopedCalculatorRegistry(const ScopedCalculatorRegistry &) = delete;
	ScopedCalculatorRegistry & operator=(const ScopedCalculatorRegistry &) = delete;
	const IDamageCalculatorScript * ordinary() const { return scripts->getDamageCalculator(); }
	void install(const std::shared_ptr<IDamageCalculatorScript> & calculator)
	{
		library->scriptTypeHandler->registerFactory(std::make_shared<CalculatorFactory>(*scripts, roster, calculator));
		const auto * textOwner = library->generaltexth.get();
		const auto textState = localizationSnapshot(*library->generaltexth);
		{
			// Even equal translations can rewrite provenance. Registration touches only this disposable copy.
			ScopedTextStore texts(*library);
			auto registrationIdentifiers = std::make_unique<CIdentifierStorage>();
			auto queryIdentifiers = std::move(library->identifiersHandler);
			auto restore = vstd::makeScopeGuard([&]() { library->identifiersHandler = std::move(queryIdentifiers); });
			library->identifiersHandler = std::move(registrationIdentifiers);
			for(size_t id = 0; id < roster.size(); ++id)
			{
				const auto & original = roster[id];
				library->scriptTypeHandler->loadObject(original.modScope, original.identifier, descriptor(original));
				expectDescriptor(library->scriptTypeHandler->getById(ScriptID(static_cast<int32_t>(id))), original, calculator, scripts->getDamageCalculator());
			}
		}
		EXPECT_EQ(library->generaltexth.get(), textOwner);
		EXPECT_EQ(localizationSnapshot(*library->generaltexth), textState);
		EXPECT_EQ(library->scriptTypeHandler->getDamageCalculator(), calculator.get());
	}
};
}
