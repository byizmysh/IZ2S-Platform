from pathlib import Path
out=Path('build/tools/web.inc')
out.parent.mkdir(parents=True,exist_ok=True)
out.write_text('R"HTML('+Path('tools/web.html').read_text()+')HTML"')
