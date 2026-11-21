(* The first slice of a proved MicroFahr compiler: a trial of HOL4 and CakeML.

   A tiny part of the language, with signed 64-bit arithmetic, locals, if and while, read-only arrays and calls, its meaning, a compiler to a copy of nanoFahr's instructions, and a theorem
   that the compiled code does what the source means. Not yet covered, and all of it needed for the real thing: machine fuel, byte encoding, locals in memory. *)
Theory slice
Ancestors
  integer list rich_list arithmetic
Libs
  intLib

val _ = temp_delsimps ["NORMEQ_CONV"];

(* ---- A copy of the part of nanoFahr's machine this needs: Machine.v and Step.v are the original ---- *)

Datatype: alu = Add | Sub | Mul | Slt | Eq | Cadd | Csub | Cmul
End

Datatype: instr = Li num int | Mov num num | Alu alu num num num | Jmp num | Bnz num num
End

Datatype: status = Running | BadPc
End

Datatype: state = <| regs : num -> int ; pc : num ; stat : status |>
End

Definition word_mod_def: word_mod : int = 18446744073709551616
End

Definition undefined_word_def: undefined_word : int = 9223372036854775808
End

Definition wrap_def: wrap (v:int) = v % word_mod
End

Definition to_signed_def:
  to_signed (x:int) = if x < undefined_word then x else x - word_mod
End

Definition checked_def:
  checked (x:int) (y:int) (s:int) =
    if x = undefined_word \/ y = undefined_word \/ s <= - undefined_word \/ undefined_word <= s
    then undefined_word else s
End

Definition alu_eval_def:
  (alu_eval Add x y = x + y) /\
  (alu_eval Sub x y = x - y) /\
  (alu_eval Mul x y = x * y) /\
  (alu_eval Slt x y = if to_signed x < to_signed y then 1 else 0) /\
  (alu_eval Eq x y = if x = y then 1 else 0) /\
  (alu_eval Cadd x y = checked x y (to_signed x + to_signed y)) /\
  (alu_eval Csub x y = checked x y (to_signed x - to_signed y)) /\
  (alu_eval Cmul x y = checked x y (to_signed x * to_signed y))
End

Definition set_reg_def:
  set_reg (r:num->int) n (v:int) = \x. if x = n then wrap v else r x
End

Definition goto_def:
  goto code r (t:num) s =
    if t < LENGTH code then s with <| regs := r ; pc := t |> else s with <| regs := r ; stat := BadPc |>
End

Definition exec_def:
  (exec code (Li a i) s = goto code (set_reg s.regs a i) (s.pc + 1) s) /\
  (exec code (Mov a b) s = goto code (set_reg s.regs a (s.regs b)) (s.pc + 1) s) /\
  (exec code (Alu f a b c) s = goto code (set_reg s.regs a (alu_eval f (s.regs b) (s.regs c))) (s.pc + 1) s) /\
  (exec code (Jmp t) s = goto code s.regs t s) /\
  (exec code (Bnz a t) s = goto code s.regs (if s.regs a <> 0 then t else s.pc + 1) s)
End

Definition step_def:
  step code s =
    if s.stat <> Running then s
    else if s.pc < LENGTH code then exec code (EL s.pc code) s
    else s with stat := BadPc
End

Definition run_def:
  (run 0 code s = s) /\
  (run (SUC n) code s = run n code (step code s))
End

Theorem run_add:
  !a b code s. run (a + b) code s = run b code (run a code s)
Proof
  Induct >> rw[run_def, ADD_CLAUSES]
QED

(* ---- What the source means, with no reference to the machine ---- *)

(* An array is its elements, in order: u8[H][W] is H rows, each an Arr of W numbers. A borrow is read-only, so an array is a value like
   any other, held by a local and passed to a call. *)
Datatype: value = Num int | Undefined | Arr (value list)
End

Datatype: op = Plus | Minus | Times
End

Datatype: exp = Const int | Var num | Bin op exp exp | Index exp exp
End

Datatype: cond = Less exp exp | Same exp exp
End

(* Call x b r args runs a function, whose statements are b and whose result is r, on the arguments' values, and puts the result in x. *)
Datatype: stmt = Skip | Assign num exp | Seq stmt stmt | If cond stmt stmt | While cond stmt | Call num stmt exp (exp list)
End

(* A signed operation gives Undefined when the result does not fit, or an input already was it. The lowest value is reserved. *)
Definition fit_def:
  fit (i:int) = if - undefined_word < i /\ i < undefined_word then Num i else Undefined
End

Definition arith_def:
  (arith Plus (Num a) (Num b) = fit (a + b)) /\
  (arith Minus (Num a) (Num b) = fit (a - b)) /\
  (arith Times (Num a) (Num b) = fit (a * b)) /\
  (arith _ _ _ = Undefined)
End

(* An element of an array. The checker proves every index in range, so a read outside an array is no program the checker passes: here it is
   Undefined, as is an index into something that is not an array. *)
Definition index_def:
  (index (Arr vs) (Num i) = if 0 <= i /\ i < &LENGTH vs then EL (integer$Num i) vs else Undefined) /\
  (index _ _ = Undefined)
End

Definition eval_def:
  (eval env (Const i) = Num i) /\
  (eval env (Var x) = env x) /\
  (eval env (Bin f a b) = arith f (eval env a) (eval env b)) /\
  (eval env (Index a i) = index (eval env a) (eval env i))
End

(* A comparison of something not proved is no program at all: the checker refuses it, so it has no meaning here. *)
Definition test_def:
  (test env (Less a b) =
     case (eval env a, eval env b) of (Num x, Num y) => SOME (x < y) | _ => NONE) /\
  (test env (Same a b) =
     case (eval env a, eval env b) of (Num x, Num y) => SOME (x = y) | _ => NONE)
End

(* A function called: its parameters are its first locals, every other local starts Undefined. *)
Definition args_env_def:
  args_env (args : value list) = \i. if i < LENGTH args then EL i args else Undefined
End

Inductive runs:
  (!env. runs env Skip env) /\
  (!env x e. runs env (Assign x e) ((x =+ eval env e) env)) /\
  (!env a b e1 e2. runs env a e1 /\ runs e1 b e2 ==> runs env (Seq a b) e2) /\
  (!env c a b e. test env c = SOME T /\ runs env a e ==> runs env (If c a b) e) /\
  (!env c a b e. test env c = SOME F /\ runs env b e ==> runs env (If c a b) e) /\
  (!env c b. test env c = SOME F ==> runs env (While c b) env) /\
  (!env c b e1 e2. test env c = SOME T /\ runs env b e1 /\ runs e1 (While c b) e2 ==> runs env (While c b) e2) /\
  (!env x b r args e. runs (args_env (MAP (eval env) args)) b e ==> runs env (Call x b r args) ((x =+ eval e r) env))
End

(* ---- The compiler. Locals in r1 to r5, temporaries from r6, conditions into r6. It compiles no array read and no call ---- *)

Definition small_def:
  small (i:int) <=> - 2147483648 <= i /\ i < 2147483648
End

Definition alu_of_def:
  (alu_of Plus = Cadd) /\ (alu_of Minus = Csub) /\ (alu_of Times = Cmul)
End

Definition comp_exp_def:
  (comp_exp (d:num) (Const i) = if d < 6 /\ small i then SOME [Li (6 + d) i] else NONE) /\
  (comp_exp d (Var x) = if d < 6 /\ x < 5 then SOME [Mov (6 + d) (x + 1)] else NONE) /\
  (comp_exp d (Bin f a b) =
     case (comp_exp d a, comp_exp (d + 1) b) of
       (SOME ca, SOME cb) => SOME (ca ++ cb ++ [Alu (alu_of f) (6 + d) (6 + d) (7 + d)])
     | _ => NONE) /\
  (comp_exp d (Index a i) = NONE)
End

Definition comp_cond_def:
  (comp_cond (Less a b) =
     case (comp_exp 0 a, comp_exp 1 b) of
       (SOME ca, SOME cb) => SOME (ca ++ cb ++ [Alu Slt 6 6 7])
     | _ => NONE) /\
  (comp_cond (Same a b) =
     case (comp_exp 0 a, comp_exp 1 b) of
       (SOME ca, SOME cb) => SOME (ca ++ cb ++ [Alu Eq 6 6 7])
     | _ => NONE)
End

Definition comp_def:
  (comp (pc:num) Skip = SOME []) /\
  (comp pc (Assign x e) =
     case comp_exp 0 e of
       SOME c => if x < 5 then SOME (c ++ [Mov (x + 1) 6]) else NONE
     | NONE => NONE) /\
  (comp pc (Seq a b) =
     case comp pc a of
       SOME ca => (case comp (pc + LENGTH ca) b of SOME cb => SOME (ca ++ cb) | NONE => NONE)
     | NONE => NONE) /\
  (comp pc (If c a b) =
     case comp_cond c of
       NONE => NONE
     | SOME cc =>
       let at_a = pc + LENGTH cc + 2 in
       case comp at_a a of
         NONE => NONE
       | SOME ca =>
         let at_b = at_a + LENGTH ca + 1 in
         case comp at_b b of
           NONE => NONE
         | SOME cb =>
           SOME (cc ++ [Bnz 6 at_a; Jmp at_b] ++ ca ++ [Jmp (at_b + LENGTH cb)] ++ cb)) /\
  (comp pc (While c b) =
     case comp_cond c of
       NONE => NONE
     | SOME cc =>
       let at_b = pc + LENGTH cc + 2 in
       case comp at_b b of
         NONE => NONE
       | SOME cb =>
         SOME (cc ++ [Bnz 6 at_b; Jmp (at_b + LENGTH cb + 1)] ++ cb ++ [Jmp pc])) /\
  (comp pc (Call x b r args) = NONE)
End

(* ---- Arithmetic: the machine's words against the source's numbers ---- *)

(* An array is never in a register: the compiler compiles no read of one. *)
Definition rep_def:
  (rep (Num i) = wrap i) /\
  (rep Undefined = undefined_word) /\
  (rep (Arr _) = undefined_word)
End

Definition value_ok_def:
  (value_ok (Num i) <=> - undefined_word < i /\ i < undefined_word) /\
  (value_ok Undefined <=> T) /\
  (value_ok (Arr _) <=> T)
End

Theorem word_mod_ne[local]:
  word_mod <> 0
Proof
  simp[word_mod_def]
QED

Theorem wrap_small[local]:
  !i. 0 <= i /\ i < word_mod ==> wrap i = i
Proof
  rw[wrap_def] >> irule INT_LESS_MOD >> simp[]
QED

Theorem wrap_negative[local]:
  !i. i < 0 /\ - word_mod <= i ==> wrap i = i + word_mod
Proof
  rw[wrap_def] >> irule INT_MOD_UNIQUE >> qexists `-1` >>
  fs[word_mod_def] >> ARITH_TAC
QED

Theorem wrap_undefined[local]:
  wrap undefined_word = undefined_word
Proof
  irule wrap_small >> simp[word_mod_def, undefined_word_def]
QED

Theorem wrap_rep[local]:
  !v. wrap (rep v) = rep v
Proof
  Cases >> simp[rep_def, wrap_undefined] >> simp[wrap_def, word_mod_ne, INT_MOD_MOD]
QED

Theorem signed_rep[local]:
  !i. value_ok (Num i) ==> to_signed (wrap i) = i /\ wrap i <> undefined_word
Proof
  gen_tac >> simp[value_ok_def] >> strip_tac >> Cases_on `0 <= i`
  >- (`wrap i = i` by (irule wrap_small >> fs[word_mod_def, undefined_word_def] >> ARITH_TAC) >>
      simp[] >> fs[to_signed_def, undefined_word_def, word_mod_def] >> rw[] >> ARITH_TAC)
  >> `wrap i = i + word_mod` by (irule wrap_negative >> fs[word_mod_def, undefined_word_def] >> ARITH_TAC)
  >> simp[] >> fs[to_signed_def, undefined_word_def, word_mod_def] >> rw[] >> ARITH_TAC
QED

Theorem wrap_checked[local]:
  !x y s. x <> undefined_word /\ y <> undefined_word ==> wrap (checked x y s) = rep (fit s)
Proof
  rw[checked_def, fit_def, rep_def, wrap_undefined] >> fs[] >> ARITH_TAC
QED

Theorem alu_arith:
  !f a b. value_ok a /\ value_ok b ==> wrap (alu_eval (alu_of f) (rep a) (rep b)) = rep (arith f a b)
Proof
  rpt strip_tac >> Cases_on `f` >> Cases_on `a` >> Cases_on `b` >>
  simp[alu_of_def, alu_eval_def, arith_def, rep_def] >>
  TRY (imp_res_tac signed_rep >> simp[wrap_checked] >> NO_TAC) >>
  simp[checked_def, wrap_undefined]
QED

Theorem value_ok_fit[local]:
  !i. value_ok (fit i)
Proof
  rw[fit_def, value_ok_def]
QED

Theorem value_ok_arith[local]:
  !f a b. value_ok (arith f a b)
Proof
  Cases >> Cases >> Cases >> simp[arith_def, value_ok_fit, value_ok_def]
QED

(* ---- The code is where it should be ---- *)

Definition code_at_def:
  code_at P (pc:num) c <=> ?pre post. P = pre ++ c ++ post /\ LENGTH pre = pc /\ post <> []
End

Theorem code_at_app[local]:
  !P pc a b. code_at P pc (a ++ b) ==> code_at P pc a /\ code_at P (pc + LENGTH a) b
Proof
  rw[code_at_def]
  >- (qexistsl [`pre`, `b ++ post`] >> simp[])
  >> qexistsl [`pre ++ a`, `post`] >> simp[]
QED

Theorem code_at_end[local]:
  !P pc c. code_at P pc c ==> pc + LENGTH c < LENGTH P
Proof
  rw[code_at_def] >> Cases_on `post` >> fs[]
QED

Theorem code_at_one[local]:
  !P pc i. code_at P pc [i] ==> pc < LENGTH P /\ EL pc P = i /\ pc + 1 < LENGTH P
Proof
  rw[code_at_def] >> Cases_on `post` >> fs[EL_APPEND2, EL_APPEND1]
  >> simp[EL_APPEND_EQN]
QED

Definition reach_def:
  reach P a b <=> ?n. run n P a = b
End

Theorem reach_refl[local]:
  !P a. reach P a a
Proof
  rw[reach_def] >> qexists `0` >> simp[run_def]
QED

Theorem reach_trans[local]:
  !P a b c. reach P a b /\ reach P b c ==> reach P a c
Proof
  rw[reach_def] >> qexists `n + n'` >> simp[run_add]
QED

Theorem reach_instr[local]:
  !P s i. code_at P s.pc [i] /\ s.stat = Running ==> reach P s (exec P i s)
Proof
  rw[reach_def] >> qexists `SUC 0` >> imp_res_tac code_at_one >>
  simp[run_def, step_def] >> gvs[]
QED

Theorem code_at_cons[local]:
  !P pc x y. code_at P pc (x :: y) ==> code_at P pc [x] /\ code_at P (pc + 1) y
Proof
  rw[] >> `code_at P pc ([x] ++ y)` by simp[] >> imp_res_tac code_at_app >> fs[]
QED

(* Every way an instruction moves the machine on. *)
Theorem reach_jmp[local]:
  !P s t. code_at P s.pc [Jmp t] /\ s.stat = Running /\ t < LENGTH P ==>
    ?s'. reach P s s' /\ s'.pc = t /\ s'.stat = Running /\ s'.regs = s.regs
Proof
  rw[] >> imp_res_tac reach_instr >> first_x_assum (irule_at Any) >> simp[exec_def, goto_def]
QED

Theorem reach_bnz[local]:
  !P s a t. code_at P s.pc [Bnz a t] /\ s.stat = Running /\ t < LENGTH P ==>
    ?s'. reach P s s' /\ s'.pc = (if s.regs a <> 0 then t else s.pc + 1) /\ s'.stat = Running /\ s'.regs = s.regs
Proof
  rw[] >> imp_res_tac reach_instr >> imp_res_tac code_at_one >> first_x_assum (irule_at Any) >>
  rw[exec_def, goto_def]
QED

Theorem reach_set[local]:
  !P s a v i. code_at P s.pc [i] /\ s.stat = Running /\ exec P i s = goto P (set_reg s.regs a v) (s.pc + 1) s ==>
    ?s'. reach P s s' /\ s'.pc = s.pc + 1 /\ s'.stat = Running /\ s'.regs = set_reg s.regs a v
Proof
  rw[] >> imp_res_tac reach_instr >> imp_res_tac code_at_one >> first_x_assum (irule_at Any) >>
  simp[goto_def]
QED

(* ---- Expressions ---- *)

Definition rel_def:
  rel env s <=> !x. x < 5 ==> s.regs (x + 1) = rep (env x)
End

Definition env_ok_def:
  env_ok env <=> !x. value_ok (env x)
End

Theorem rel_kept[local]:
  !env s s' d. rel env s /\ (!r. r < 6 + d ==> s'.regs r = s.regs r) ==> rel env s'
Proof
  rw[rel_def] >> `x + 1 < 6 + d` by simp[] >> res_tac >> gvs[]
QED

val split_code =
  rpt (FIRST [qpat_x_assum `code_at _ _ (_ ++ _)` (strip_assume_tac o MATCH_MP code_at_app),
              qpat_x_assum `code_at _ _ (_ :: _ :: _)` (strip_assume_tac o MATCH_MP code_at_cons),
              qpat_x_assum `code_at _ _ (_ :: _ ++ _)` (strip_assume_tac o MATCH_MP code_at_cons)]);

Theorem comp_exp_correct:
  !e d c pc P s env.
    comp_exp d e = SOME c /\ code_at P pc c /\ s.pc = pc /\ s.stat = Running /\ env_ok env /\ rel env s ==>
    ?s'. reach P s s' /\ s'.pc = pc + LENGTH c /\ s'.stat = Running /\
         s'.regs (6 + d) = rep (eval env e) /\ value_ok (eval env e) /\
         !r. r < 6 + d ==> s'.regs r = s.regs r
Proof
  Induct
  >- (rw[comp_exp_def, eval_def] >>
      qspecl_then [`P`, `s`, `6 + d`, `i`, `Li (6 + d) i`] mp_tac reach_set >>
      simp[exec_def] >> strip_tac >> first_x_assum (irule_at Any) >>
      simp[set_reg_def, rep_def, value_ok_def] >> fs[small_def, undefined_word_def] >> ARITH_TAC)
  >- (rw[comp_exp_def, eval_def] >>
      qspecl_then [`P`, `s`, `6 + d`, `s.regs (n + 1)`, `Mov (6 + d) (n + 1)`] mp_tac reach_set >>
      simp[exec_def] >> strip_tac >> first_x_assum (irule_at Any) >>
      gvs[set_reg_def, rel_def, env_ok_def, wrap_rep])
  >- (rpt strip_tac >> rename [`Bin f a b`]
  >> gvs[comp_exp_def, eval_def, AllCaseEqs()] >> split_code >> fs[]
  >> qpat_x_assum `!d c P s env. comp_exp d a = _ /\ _ ==> _` (qspecl_then [`d`, `ca`, `P`, `s`, `env`] mp_tac)
  >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
  >> `rel env s1` by (irule rel_kept >> qexistsl [`d`, `s`] >> simp[])
  >> qpat_x_assum `!d c P s env. comp_exp d b = _ /\ _ ==> _` (qspecl_then [`d + 1`, `cb`, `P`, `s1`, `env`] mp_tac)
  >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
  >> qspecl_then [`P`, `s2`, `d + 6`, `alu_eval (alu_of f) (s2.regs (d + 6)) (s2.regs (d + 7))`, `Alu (alu_of f) (d + 6) (d + 6) (d + 7)`] mp_tac reach_set
  >> impl_tac >- (simp[exec_def] >> gvs[])
  >> disch_then (qx_choose_then `s3` strip_assume_tac) >> qexists `s3` >> rpt conj_tac
  >- metis_tac[reach_trans]
  >- simp[]
  >- simp[]
  >- (`s2.regs (d + 6) = rep (eval env a)` by simp[] >> simp[set_reg_def, alu_arith])
  >- simp[value_ok_arith]
  >> rw[set_reg_def])
  >> rw[comp_exp_def]
QED

(* ---- Conditions ---- *)

Theorem wrap_bit[local]:
  wrap 1 = 1 /\ wrap 0 = 0
Proof
  conj_tac >> irule wrap_small >> simp[word_mod_def]
QED

Theorem cond_glue[local]:
  !a b ca cb pc P s env x y (h:int -> int -> bool) f.
    comp_exp 0 a = SOME ca /\ comp_exp 1 b = SOME cb /\
    code_at P pc (ca ++ cb ++ [Alu f 6 6 7]) /\ s.pc = pc /\ s.stat = Running /\ env_ok env /\ rel env s /\
    eval env a = Num x /\ eval env b = Num y /\
    (!u v. value_ok (Num u) /\ value_ok (Num v) ==> (wrap (alu_eval f (wrap u) (wrap v)) <> 0 <=> h u v)) ==>
    ?s'. reach P s s' /\ s'.pc = pc + LENGTH (ca ++ cb ++ [Alu f 6 6 7]) /\ s'.stat = Running /\
         (s'.regs 6 <> 0 <=> h x y) /\ !r. r < 6 ==> s'.regs r = s.regs r
Proof
  rw[] >> split_code >> fs[]
  >> qspecl_then [`a`, `0`, `ca`, `s.pc`, `P`, `s`, `env`] mp_tac comp_exp_correct
  >> simp[rep_def] >> disch_then (qx_choose_then `s1` strip_assume_tac)
  >> `rel env s1` by (irule rel_kept >> qexistsl [`0`, `s`] >> simp[])
  >> qspecl_then [`b`, `1`, `cb`, `s1.pc`, `P`, `s1`, `env`] mp_tac comp_exp_correct
  >> simp[rep_def] >> disch_then (qx_choose_then `s2` strip_assume_tac)
  >> qspecl_then [`P`, `s2`, `6`, `alu_eval f (s2.regs 6) (s2.regs 7)`, `Alu f 6 6 7`] mp_tac reach_set
  >> impl_tac >- (simp[exec_def] >> gvs[])
  >> disch_then (qx_choose_then `s3` strip_assume_tac) >> qexists `s3` >> rpt conj_tac
  >- metis_tac[reach_trans]
  >- simp[]
  >- simp[]
  >- (`s2.regs 6 = wrap x` by simp[] >> simp[set_reg_def] >> first_x_assum irule >> simp[])
  >> rw[set_reg_def]
QED

Theorem comp_cond_correct:
  !c cc pc P s env b.
    comp_cond c = SOME cc /\ code_at P pc cc /\ s.pc = pc /\ s.stat = Running /\ env_ok env /\ rel env s /\ test env c = SOME b ==>
    ?s'. reach P s s' /\ s'.pc = pc + LENGTH cc /\ s'.stat = Running /\
         (s'.regs 6 <> 0 <=> b) /\ !r. r < 6 ==> s'.regs r = s.regs r
Proof
  Cases >> rw[comp_cond_def, test_def, AllCaseEqs()]
  >- (qspecl_then [`e`, `e0`, `ca`, `cb`, `s.pc`, `P`, `s`, `env`, `x`, `y`, `\u v. u < v`, `Slt`] mp_tac cond_glue >>
      simp[] >> impl_tac >> simp[] >> rw[alu_eval_def] >> imp_res_tac signed_rep >> rw[wrap_bit] >> fs[])
  >> qspecl_then [`e`, `e0`, `ca`, `cb`, `s.pc`, `P`, `s`, `env`, `x`, `y`, `\u v. u = v`, `Eq`] mp_tac cond_glue
  >> simp[] >> impl_tac >> simp[] >> rw[alu_eval_def] >> rw[wrap_bit]
  >> metis_tac[signed_rep]
QED

(* ---- Statements: the theorem ---- *)

val unpack = fn pat =>
  qpat_x_assum pat (strip_assume_tac o SIMP_RULE (srw_ss()) [Once comp_def, AllCaseEqs(), LET_THM]);

(* Splits code_at over a list, down to single instructions. *)
fun split_cons (g as (asl, _)) =
  let
    fun try th =
      let
        val (f, args) = strip_comb (concl th)
        val l = List.last args
        val (_, y) = listSyntax.dest_cons l
      in
        if fst (dest_const f) = "code_at" andalso not (listSyntax.is_nil y)
        then SOME th else NONE
      end handle HOL_ERR _ => NONE
    val hit = first_x_assum (fn th => case try th of
        SOME t => strip_assume_tac (MATCH_MP code_at_cons t)
      | NONE => raise mk_HOL_ERR "slice" "split_cons" "none")
  in hit g end;

val split_all =
  rpt (FIRST [qpat_x_assum `code_at _ _ (_ ++ _)` (strip_assume_tac o MATCH_MP code_at_app), split_cons]);

Theorem rel_regs[local]:
  !env a b. rel env a /\ b.regs = a.regs ==> rel env b
Proof
  rw[rel_def]
QED

Theorem comp_correct:
  !env st env'. runs env st env' ==>
    !pc code P s.
      comp pc st = SOME code /\ code_at P pc code /\ s.pc = pc /\ s.stat = Running /\ env_ok env /\ rel env s ==>
      ?s'. reach P s s' /\ s'.pc = pc + LENGTH code /\ s'.stat = Running /\ rel env' s' /\ env_ok env'
Proof
  ho_match_mp_tac runs_ind >> rpt conj_tac
  >- (rw[comp_def] >> qexists `s` >> simp[reach_refl])
  (* Assign *)
  >- (rw[] >> unpack `comp _ (Assign _ _) = _` >> gvs[] >> split_all >> fs[]
      >> qspecl_then [`e`, `0`, `c`, `s.pc`, `P`, `s`, `env`] mp_tac comp_exp_correct
      >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
      >> qspecl_then [`P`, `s1`, `x + 1`, `s1.regs 6`, `Mov (x + 1) 6`] mp_tac reach_set
      >> impl_tac >- (simp[exec_def] >> gvs[])
      >> disch_then (qx_choose_then `s2` strip_assume_tac) >> qexists `s2` >> rpt conj_tac
      >- (irule reach_trans >> qexists `s1` >> simp[])
      >- simp[]
      >- simp[]
      >- (simp[rel_def, combinTheory.APPLY_UPDATE_THM] >> qx_gen_tac `v` >> strip_tac
          >> Cases_on `x = v`
          >- simp[set_reg_def, wrap_rep]
          >> `s1.regs (v + 1) = s.regs (v + 1)` by simp[]
          >> fs[rel_def, set_reg_def])
      >> fs[env_ok_def, combinTheory.APPLY_UPDATE_THM] >> rw[])
  (* Seq *)
  >- (rw[] >> rename [`comp _ (Seq a b) = _`] >> unpack `comp _ (Seq _ _) = _` >> gvs[] >> split_all >> fs[]
      >> qpat_x_assum `!code P s. comp s.pc a = _ /\ _ ==> _` (qspecl_then [`ca`, `P`, `s`] mp_tac)
      >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
      >> qpat_x_assum `!code P s. comp s.pc b = _ /\ _ ==> _` (qspecl_then [`cb`, `P`, `s1`] mp_tac)
      >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
      >> qexists `s2` >> simp[] >> irule reach_trans >> qexists `s1` >> simp[])
  (* If, true *)
  >- (rw[] >> rename [`comp _ (If c a b) = _`] >> unpack `comp _ (If _ _ _) = _` >> gvs[] >> split_all >> imp_res_tac code_at_end >> fs[]
      >> qspecl_then [`c`, `cc`, `s.pc`, `P`, `s`, `env`, `T`] mp_tac comp_cond_correct
      >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
      >> `rel env s1` by (irule rel_kept >> qexistsl [`0`, `s`] >> simp[])
      >> qspecl_then [`P`, `s1`, `6`, `s.pc + LENGTH cc + 2`] mp_tac reach_bnz
      >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
      >> `rel env s2` by (irule rel_regs >> qexists `s1` >> simp[])
      >> qpat_x_assum `!code P s. comp s.pc a = _ /\ _ ==> _` (qspecl_then [`ca`, `P`, `s2`] mp_tac)
      >> simp[] >> disch_then (qx_choose_then `s3` strip_assume_tac)
      >> qspecl_then [`P`, `s3`, `s.pc + LENGTH cc + 2 + LENGTH ca + 1 + LENGTH cb`] mp_tac reach_jmp
      >> simp[] >> disch_then (qx_choose_then `s4` strip_assume_tac)
      >> qexists `s4` >> simp[] >> conj_tac
      >- (irule reach_trans >> qexists `s1` >> simp[] >> irule reach_trans >> qexists `s2` >> simp[] >> irule reach_trans >> qexists `s3` >> simp[])
      >> irule rel_regs >> qexists `s3` >> simp[])
  (* If, false *)
  >- (rw[] >> rename [`comp _ (If c a b) = _`] >> unpack `comp _ (If _ _ _) = _` >> gvs[] >> split_all >> imp_res_tac code_at_end >> fs[]
      >> qspecl_then [`c`, `cc`, `s.pc`, `P`, `s`, `env`, `F`] mp_tac comp_cond_correct
      >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
      >> `rel env s1` by (irule rel_kept >> qexistsl [`0`, `s`] >> simp[])
      >> qspecl_then [`P`, `s1`, `6`, `s.pc + LENGTH cc + 2`] mp_tac reach_bnz
      >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
      >> `rel env s2` by (irule rel_regs >> qexists `s1` >> simp[])
      >> qspecl_then [`P`, `s2`, `s.pc + LENGTH cc + 2 + LENGTH ca + 1`] mp_tac reach_jmp
      >> simp[] >> disch_then (qx_choose_then `s3` strip_assume_tac)
      >> `rel env s3` by (irule rel_regs >> qexists `s2` >> simp[])
      >> qpat_x_assum `!code P s. comp s.pc b = _ /\ _ ==> _` (qspecl_then [`cb`, `P`, `s3`] mp_tac)
      >> simp[] >> disch_then (qx_choose_then `s4` strip_assume_tac)
      >> qexists `s4` >> simp[] >> irule reach_trans >> qexists `s1` >> simp[] >> irule reach_trans >> qexists `s2` >> simp[] >> irule reach_trans >> qexists `s3` >> simp[])
  (* While, done *)
  >- (rw[] >> rename [`comp _ (While c b) = _`] >> unpack `comp _ (While _ _) = _` >> gvs[] >> split_all >> imp_res_tac code_at_end >> fs[]
      >> qspecl_then [`c`, `cc`, `s.pc`, `P`, `s`, `env`, `F`] mp_tac comp_cond_correct
      >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
      >> `rel env s1` by (irule rel_kept >> qexistsl [`0`, `s`] >> simp[])
      >> qspecl_then [`P`, `s1`, `6`, `s.pc + LENGTH cc + 2`] mp_tac reach_bnz
      >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
      >> qspecl_then [`P`, `s2`, `s.pc + LENGTH cc + 2 + LENGTH cb + 1`] mp_tac reach_jmp
      >> simp[] >> disch_then (qx_choose_then `s3` strip_assume_tac)
      >> qexists `s3` >> simp[] >> conj_tac
      >- (irule reach_trans >> qexists `s1` >> simp[] >> irule reach_trans >> qexists `s2` >> simp[])
      >> irule rel_regs >> qexists `s2` >> simp[] >> irule rel_regs >> qexists `s1` >> simp[])
  (* While, another turn *)
  >- (rw[] >> rename [`comp _ (While c b) = _`]
  >> qpat_assum `comp _ (While _ _) = _` (fn th => strip_assume_tac (SIMP_RULE (srw_ss()) [Once comp_def, AllCaseEqs(), LET_THM] th))
  >> qpat_assum `code_at _ _ code` (fn th =>
       qpat_assum `_ = code` (fn eq => assume_tac (PURE_REWRITE_RULE [GSYM eq] th)))
  >> split_all >> imp_res_tac code_at_end >> fs[]
  >> qspecl_then [`c`, `cc`, `s.pc`, `P`, `s`, `env`, `T`] mp_tac comp_cond_correct
  >> simp[] >> disch_then (qx_choose_then `s1` strip_assume_tac)
  >> `rel env s1` by (irule rel_kept >> qexistsl [`0`, `s`] >> simp[])
  >> qspecl_then [`P`, `s1`, `6`, `s.pc + LENGTH cc + 2`] mp_tac reach_bnz
  >> simp[] >> disch_then (qx_choose_then `s2` strip_assume_tac)
  >> `rel env s2` by (irule rel_regs >> qexists `s1` >> simp[])
  >> qpat_x_assum `!code P s. comp s.pc b = _ /\ _ ==> _` (qspecl_then [`cb`, `P`, `s2`] mp_tac)
  >> simp[] >> disch_then (qx_choose_then `s3` strip_assume_tac)
  >> qspecl_then [`P`, `s3`, `s.pc`] mp_tac reach_jmp
  >> simp[] >> disch_then (qx_choose_then `s4` strip_assume_tac)
  >> `rel env' s4` by (irule rel_regs >> qexists `s3` >> simp[])
  >> qpat_x_assum `!code P s. comp s.pc (While c b) = _ /\ _ ==> _` (qspecl_then [`code`, `P`, `s4`] mp_tac)
  >> simp[] >> disch_then (qx_choose_then `s5` strip_assume_tac)
  >> qexists `s5` >> simp[] >> irule reach_trans >> qexists `s1` >> simp[] >> irule reach_trans >> qexists `s2` >> simp[] >> irule reach_trans >> qexists `s3` >> simp[] >> irule reach_trans >> qexists `s4` >> simp[])
  (* Call: not compiled *)
  >> rw[comp_def]
QED

(* The theorem of the slice. A whole program, placed at the start of the machine's code, starting with its locals where the source says they are, finishes at
   the end of its code with its locals holding what the source says they hold, Undefined included. *)
Theorem compiled_program_correct:
  !st env env' code rest s.
    runs env st env' /\ comp 0 st = SOME code /\ rest <> [] /\ s.pc = 0 /\ s.stat = Running /\
    env_ok env /\ (!x. x < 5 ==> s.regs (x + 1) = rep (env x)) ==>
    ?n s'. run n (code ++ rest) s = s' /\ s'.stat = Running /\ s'.pc = LENGTH code /\
           !x. x < 5 ==> s'.regs (x + 1) = rep (env' x)
Proof
  rw[] >> drule comp_correct >>
  disch_then (qspecl_then [`0`, `code`, `code ++ rest`, `s`] mp_tac) >>
  impl_tac
  >- (simp[rel_def, code_at_def] >> qexistsl [`[]`, `rest`] >> simp[])
  >> rw[reach_def, rel_def] >> qexists `n` >> simp[]
QED

