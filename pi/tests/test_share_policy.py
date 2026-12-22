from easyscreen_pi import web
from easyscreen_pi.config import Config


def test_blank_share_email_uses_default(tmp_path):
    path = tmp_path / "pi.conf"
    path.write_text("[share]\nemail =\n")
    assert Config(str(path)).share_email == "easyscreenpi@outlook.com"


def test_custom_share_email_is_kept(tmp_path):
    path = tmp_path / "pi.conf"
    path.write_text("[share]\nemail = me@example.com\n")
    assert Config(str(path)).share_email == "me@example.com"


def test_page_previews_the_report_it_sends():
    source = open(web.__file__, encoding="utf-8").read()
    assert 'id="shjson"' in source
    assert '$("shjson").textContent=JSON.stringify(shData()' in source


def test_consent_notice_beside_both_share_buttons():
    source = open(web.__file__, encoding="utf-8").read()
    assert source.count('class="mu consent"') == 2
