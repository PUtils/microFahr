(* The slice's compiler, as a CakeML program: HOL functions translated with a theorem at each step. It compiles one built-in program, summing 1 to 10, and
   prints nanoFahr assembly. A real compiler would read its source. Only the printing is new here, and it is not covered by comp_correct. *)
Theory sliceProg
Ancestors
  slice mlint mlstring fromSexp simpleSexpParse
Libs
  preamble basis

val _ = translation_extends "basisProg";
val _ = hide_environments true;

Definition reg_text_def:
  reg_text (n:num) = concat [strlit "r"; num_to_str n]
End

Definition int_text_def:
  int_text (i:int) =
    if i < 0 then concat [strlit "-"; num_to_str (Num (ABS i))] else num_to_str (Num (ABS i))
End

Definition alu_text_def:
  (alu_text Add = strlit "add") /\ (alu_text Sub = strlit "sub") /\ (alu_text Mul = strlit "mul") /\
  (alu_text Slt = strlit "slt") /\ (alu_text Eq = strlit "eq") /\ (alu_text Cadd = strlit "cadd") /\
  (alu_text Csub = strlit "csub") /\ (alu_text Cmul = strlit "cmul")
End

Definition label_text_def:
  label_text (n:num) = concat [strlit "L"; num_to_str n]
End

Definition instr_text_def:
  (instr_text (Li a i) = concat [strlit "li "; reg_text a; strlit ", "; int_text i]) /\
  (instr_text (Mov a b) = concat [strlit "mov "; reg_text a; strlit ", "; reg_text b]) /\
  (instr_text (Alu f a b c) =
     concat [alu_text f; strlit " "; reg_text a; strlit ", "; reg_text b; strlit ", "; reg_text c]) /\
  (instr_text (Jmp t) = concat [strlit "jmp "; label_text t]) /\
  (instr_text (Bnz a t) = concat [strlit "bnz "; reg_text a; strlit ", "; label_text t])
End

Definition lines_text_def:
  (lines_text (n:num) [] = [concat [label_text n; strlit ": halt r1\n"]]) /\
  (lines_text n (i :: rest) =
     concat [label_text n; strlit ": "; instr_text i; strlit "\n"] :: lines_text (n + 1) rest)
End

Definition demo_def:
  demo =
    Seq (Assign 0 (Const 0))
      (Seq (Assign 1 (Const 1))
        (While (Less (Var 1) (Const 11))
          (Seq (Assign 0 (Bin Plus (Var 0) (Var 1)))
               (Assign 1 (Bin Plus (Var 1) (Const 1))))))
End

Definition output_def:
  output (u:unit) =
    case comp 0 demo of
      NONE => strlit "this program cannot be compiled\n"
    | SOME code => concat (strlit ".code\n" :: lines_text 0 code)
End

val _ = register_type ``:op``;
val _ = register_type ``:exp``;
val _ = register_type ``:cond``;
val _ = register_type ``:stmt``;
val _ = register_type ``:alu``;
val _ = register_type ``:instr``;
val r = translate small_def;
val r = translate alu_of_def;
val r = translate comp_exp_def;
val r = translate comp_cond_def;
val r = translate comp_def;
val r = translate reg_text_def;
val r = translate int_text_def;
val r = translate alu_text_def;
val r = translate label_text_def;
val r = translate instr_text_def;
val r = translate lines_text_def;
val r = translate demo_def;
val r = translate output_def;

val main = process_topdecs `fun main u = TextIO.print (output ());`;
val _ = append_prog main;

val call = process_topdecs `val _ = main ();`;
val whole = rhs (concl (EVAL (listSyntax.mk_append (get_prog (get_ml_prog_state ()), call))));
val text = rhs (concl (EVAL ``print_sexp (listsexp (MAP decsexp ^whole))``));
val out = TextIO.openOut "slice.sexp";
val _ = TextIO.output (out, stringSyntax.fromHOLstring text);
val _ = TextIO.closeOut out;
