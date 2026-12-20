asm("\
	.text\n\
	.align 8\n\
	.globl swab\n\
	.type swab,@function\n\
swab:\n\
	dcbt		0,%r3\n\
	srawi.	%r5,%r5,1\n\
	bc			4,gt,.exit\n\
	andi.		%r7,%r3,3		# Check if we start on an address evenly divisible by 4.\n\
	li			%r6,0\n\
	bc			4,gt,.preploop\n\
	lhbrx		%r7,%r6,%r3		# Fix alignment if needed.\n\
	sthx		%r7,%r6,%r4\n\
	addi		%r6,%r6,2\n\
	subi		%r5,%r5,1\n\
.preploop:\n\
	clrlwi	%r8,%r5,31		# Remember if the number of 16-bit words is odd.\n\
	srawi.	%r5,%r5,1		# Number of 32-bit words to half-swap.\n\
	bc			4,gt,.lastword	# None: at most one 16-bit word is left.\n\
	mtctr		%r5\n\
.loop:							# Loop is 'unrolled' by reading/writing 32-bit words.\n\
	lwbrx		%r7,%r6,%r3\n\
	rotlwi	%r7,%r7,16\n\
	stwx		%r7,%r6,%r4\n\
	addi		%r6,%r6,4\n\
	bdnz		.loop\n\
.lastword:\n\
	cmpwi		%r8,0\n\
	bc			12,eq,.exit		# Even number of 16-bit words: done.\n\
	lhbrx		%r7,%r6,%r3		# Fix last 16-bit word; r6 is its offset.\n\
	sthx		%r7,%r6,%r4\n\
.exit:\n\
	or			%r3,%r4,%r4\n\
	blr\n\
");
