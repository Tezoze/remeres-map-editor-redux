#ifndef RME_TESTS_SUPPORT_SPAWN_SAMPLE_H_
#define RME_TESTS_SUPPORT_SPAWN_SAMPLE_H_

#include <format>
#include <string>

namespace rme::test {

	/// Everything a spawn file of the server can hold, in the form the editor writes.
	[[nodiscard]] inline std::string SpawnSample() {
		std::string same;
		for (int i = 0; i < 18; ++i) {
			same += "\t\t<monster name=\"Orc\" x=\"0\" y=\"0\" z=\"7\" spawntime=\"600\" />\n";
		}
		return std::format(
			R"(<?xml version="1.0"?>
<!-- Made by hand -->
<spawns>
	<spawn centerx="300" centery="300" centerz="7" radius="0">
{}	</spawn>
	<!-- The shop
		and its keeper -->
	<spawn centerx="100" centery="100" centerz="7" radius="50">
		<npc name="Mr. &quot;Sam&quot; &amp; Son" x="-1" y="2" z="7" spawntime="60" direction="2" />
		<!-- his dog -->
		<monster name="Dog" x="0" y="0" z="8" />
		<npc name="thanita" x="0" y="0" z="7" spawntime="60" />
	</spawn>
	<tvpspawn centerx="100" centery="100" centerz="7" monstername="Rat" spawntime="60" amount="2" radius="5" />
	<spawn centerx="110" centery="100" centerz="7" radius="99">
		<monsters x="1" y="1" spawntime="90">
			<monster name="Rat" chance="60" />
			<monster name="Cave Rat" chance="40" />
		</monsters>
		<monster name="Bat" x="3" y="-4" spawntime="0" direction="0" note="keep" />
	</spawn>
	<spawn centerx="101" centery="100" centerz="7" monstername="Bug" amount="3" />
	<spawn centerx="102" centery="100" centerz="0" radius="5000" area="north" />
	<spawn centerx="103" centery="100" centerz="7">
		<monster name="Wolf" x="0" y="0" z="7" spawntime="1" />
	</spawn>
	<?note for a program?>
</spawns>
<!-- The end -->
)",
			same
		);
	}

} // namespace rme::test

#endif // RME_TESTS_SUPPORT_SPAWN_SAMPLE_H_
