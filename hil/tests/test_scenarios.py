from hil.scenarios import SCENARIOS


def test_scenarios_defined():
    assert set(SCENARIOS) == {"steady", "heat", "cool", "hover", "disturb", "unplug"}
    for s in SCENARIOS.values():
        assert s.duration_s > 0 and s.thao_tac and s.kiem
        assert s.dac is True
