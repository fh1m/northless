from northless_station.serial_reader import parse_csv


def test_parse_fix_line():
    s = parse_csv("30018,1,1,30.19,-148.00,274.88,1003.34,-0.10,19530,1,10,23.762500,90.378600")
    assert s is not None
    assert s.fix and s.sats == 10
    assert abs(s.lat - 23.762500) < 1e-6
    assert s.bno_ok and s.baro_ok


def test_parse_rejects_banner():
    assert parse_csv("I2C scan (SDA=GPIO5 D4, SCL=GPIO6 D5):") is None
    assert parse_csv("") is None


def test_a_missing_sensor_is_null_and_not_nan():
    import json

    from northless_station.mailbox import Mailbox

    box = Mailbox()
    box.put_nav(parse_csv("5433,0,1,nan,nan,nan,1004.07,0.23,2640,1,9,23.762500,90.378600"))
    snap = json.loads(json.dumps(box.snapshot(), allow_nan=False))  # raises if a nan got through
    assert snap["nav"]["yaw"] is None
    assert snap["nav"]["lat"] == 23.7625
