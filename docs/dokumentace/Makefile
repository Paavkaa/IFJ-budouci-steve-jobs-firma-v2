# Překlad dokumentace (viz OSNOVA.md, sekce Sestavení):
#   make        -> dokumentace.pdf s osnovou (šedé body k rozepsání)
#   make final  -> final/dokumentace.pdf bez osnovy, tohle jde do archivu

DOC := dokumentace
FINAL := final
SRC := $(DOC).tex $(wildcard sekce/*.tex) $(wildcard obrazky/*)
LATEX := pdflatex -interaction=nonstopmode -halt-on-error

all: $(DOC).pdf

final: $(FINAL)/$(DOC).pdf

# Dva průchody kvůli odkazům a obsahu
$(DOC).pdf: $(SRC)
	$(LATEX) $(DOC).tex
	$(LATEX) $(DOC).tex

# \finalni vypne vysázení osnovy; vlastní adresář, aby se varianty nepřepisovaly
$(FINAL)/$(DOC).pdf: $(SRC)
	mkdir -p $(FINAL)
	$(LATEX) -output-directory=$(FINAL) '\def\finalni{}\input{$(DOC).tex}'
	$(LATEX) -output-directory=$(FINAL) '\def\finalni{}\input{$(DOC).tex}'

clean:
	rm -f $(addprefix $(DOC).,aux log out toc lof lot fls fdb_latexmk synctex.gz pdf)
	rm -rf $(FINAL)

.PHONY: all final clean
