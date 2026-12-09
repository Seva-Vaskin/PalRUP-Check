#!/bin/bash

###################
##
## Runs a single Pal complete with:
##  - local chack
##  - redistribute
##  - confirm
##  - validate
##  - cleanup
##
## To be executed independantly on distributed Systems.
##
##################

glob_start=$(date +%s.%N)
print_glob_time() {
    glob_end=$(date +%s.%N)
    elapsed=$( echo "$glob_end - $glob_start" | bc )
    echo "GLOB_WC_TIME=$elapsed" &>> "$log"
}

handle_sigterm() {
    echo "caught SIGTERM - TERMINATE" &>> "$log"
    print_glob_time
    exit 1
}
trap 'handle_sigterm' SIGTERM

# unique pal id
id=$1
shift 1

# defaults for optional parameters
palrup_binary=1
read_buffer_size=16384  #  16 MiB
redist_strat=3
write_buffer_size=16384 #  16 MiB
merge_buffer_size=8192  #   8 MiB
q_size=409600           # 400 MiB
q_alpha=0.5
use_drup=0
full_check=1
convert=0
best_effort=0
timeout=9999

## parse args
for arg in "$@"; do
    case $arg in
        -num-solvers=*)
            num_solvers="${arg#*=}" ;;
        -palrup-path=*)
            palrup_path="${arg#*=}" ;;
        -working-path=*)
            working_path="${arg#*=}" ;;
        -formula-path=*)
            formula_path="${arg#*=}" ;;
        -log-dir=*)
            log_dir="${arg#*=}" ;;
        -timeout=*)
            timeout="${arg#*=}"
            TIMEOUT=$timeout       # save original timeout
            ;;

        # optional
        -palrup-binary=*)
            palrup_binary="${arg#*=}" ;;
        -read-buffer-size=*)
            read_buffer_size="${arg#*=}" ;;
        -redist-strat=*)
            redist_strat="${arg#*=}" ;;
        -write-buffer-size=*)
            write_buffer_size="${arg#*=}" ;;
        -merge-buffer-size=*)
            merge_buffer_size="${arg#*=}" ;;
        -q-size=*)
            q_size="${arg#*=}" ;;
        -q-alpha=*)
            q_alpha="${arg#*=}" ;;
        -use-drup=*)
            use_drup="${arg#*=}" ;;
        -convert=*)
            convert="${arg#*=}" ;;
        -full-check=*)
            full_check="${arg#*=}" ;;
        -best-effort=*)
            best_effort="${arg#*=}" ;;
        -decomp-exe=*)
            decomp_exe="${arg#*=}" ;;

        *)
            echo "Unknown arg $arg - ABORT"
            exit 1
            ;;
    esac
done

# Adapt convert option
if [[ $convert -eq 1 && $full_check -eq 0 ]]; then convert=2; fi

check_timeout() {
    curr_time=$(date +%s.%N)
    if (( $( echo "($curr_time - $glob_start) > $timeout" | bc ) )); then
        print_glob_time
        echo "TIMEOUT in pal $id/$comm_size with message: \"$1\""
        echo "TIMEOUT" &>> "$log"
        exit 1
    fi
    if [[ -d "$working_path/.error" ]]; then
        print_glob_time
        echo "ERROR detected" &>> "$log"
        exit 1
    fi
}

check_short_timeout() {
    start=$glob_start
    if [[ $2 ]]; then start=$2; fi
    curr_time=$(date +%s.%N)
    if (( $( echo "($curr_time - $start) > 10" | bc ) )); then
        print_glob_time
        echo "SHORT TIMEOUT in pal $id/$comm_size with message: \"$1\""
        echo "SHORT TIMEOUT" &>> "$log"
        echo "----- INFO DUMP $working_path -----" &>> "$log"
        echo "$(ls -l -R $working_path)" &>> "$log"
        echo "----- END INFO DUMP $working_path -----" &>> "$log"
        echo "----- INFO DUMP $palrup_path -----" &>> "$log"
        echo "$(ls -l -R $palrup_path)" &>> "$log"
        echo "----- END INFO DUMP $palrup_path -----" &>> "$log"
        echo "SHORT TIMEOUT" &>> "$log"
        exit 1
    fi
    if [[ -d "$working_path/.error" ]]; then
        print_glob_time
        echo "ERROR detected" &>> "$log"
        exit 1
    fi
}

check_res() {
    if [[ $res -ne 0 ]]; then
        print_glob_time
        echo "Abort after error" &>> "$log"
        exit $res
    fi
}

finish() {

    # validate checking procedure distributed via a binary tree by checking childrens .check_ok
    val_start=$(date +%s.%N)
    child_id=$((($id*2)+1))
    child_paths=()
    if (( $child_id < $num_solvers )); then child_paths+=("$working_path/$(($child_id/$root_ceil))/$child_id/"); fi
    if (( $(($child_id+1)) < $num_solvers )); then child_paths+=("$working_path/$((($child_id+1)/$root_ceil))/$(($child_id+1))/"); fi
    
    if [[ ${#child_paths[@]} -eq 0 ]]; then
        # validate self
        if [[ -d "$working_path/$dir_hierarchy/$id/.check_ok" ]]; then
            mkdir "$working_path/$dir_hierarchy/$id/.valid"
        fi
    else
        # wait for children
        start=$(date +%s.%N)
        echo "wait until children are finished.." &>> "$log"
        until [[ $(find -O3 ${child_paths[@]} -name .done 2>/dev/null | wc -l) -eq ${#child_paths[@]} ]]; do
            check_timeout "wait until children are finished.."
            sleep 0.1;
        done
        end=$(date +%s.%N)
        elapsed=$( echo "$end - $start" | bc )
        echo "VAL_WC_WAIT_TIME=$elapsed" &>> "$log"
    
        # validate self and children
        if [[ -d "$working_path/$dir_hierarchy/$id/.check_ok" && $(find -O3 ${child_paths[@]} -name .valid 2>/dev/null | wc -l) -eq ${#child_paths[@]} ]]; then
            mkdir "$working_path/$dir_hierarchy/$id/.valid"
            echo "VALIDATED self & children" &>> "$log"
        fi
    fi
    val_end=$(date +%s.%N)
    val_elapsed=$( echo "$val_end - $val_start" | bc )
    echo "VAL_WC_TIME=$val_elapsed" &>> "$log"

    # leave marker, that execution is finished
    mkdir $working_path/$dir_hierarchy/$id/.done
    print_glob_time

    if [[ $full_check -eq 0 ]]; then
        echo "Finished execution of pal $id/$comm_size after local check"
    else
        echo "Finished execution of pal $id/$comm_size"
    fi
    exit 0
}

##########
## init ##
##########
root=$(echo "sqrt ( $num_solvers )" | bc -l)
root_floor=${root%.*}
comm_size=$(($root_floor**2))
root_ceil=$root_floor
if (( $comm_size < $num_solvers )); then
    root_ceil=$(($root_floor+1))
    comm_size=$(($root_ceil**2))
fi
dir_hierarchy=$(($id/$root_ceil))

# Avoid edgecases in pal_launcher
if [[ $id -ge $comm_size ]]; then exit; fi

if [[ $best_effort -eq 1 && $(find $palrup_path/$dir_hierarchy/$id -name out.palrup*) ]]; then
    use_drup=0
elif [[ $best_effort -eq 1 ]]; then
    use_drup=1
fi

log="$log_dir/pals/$dir_hierarchy/$id.out"
if [[ $use_drup -eq 1 ]]; then log="$log_dir/pals/$dir_hierarchy/$id.out"; fi
fragment_file_name="out.palrup"
if [[ $use_drup -eq 1 ]]; then fragment_file_name="out.padrup"; fi

echo "Initiated pal $id/$comm_size. Original solver count was $num_solvers" &>> "$log"
echo "Calculated root=$root, roof_floor=$root_floor, root_ceil=$root_ceil, comm_size=$comm_size, expected_proxy=$expected_proxy" &>> "$log"
echo "Decided on fragment_file_name: $fragment_file_name" &>> "$log"
echo "prepared log dir at $log" &>> "$log"
echo "read env variables:" &>> "$log"
echo "num_solvers: $num_solvers" &>> "$log"
echo "palrup_path: $palrup_path" &>> "$log"
echo "working_path: $working_path" &>> "$log"
echo "formula_path: $formula_path" &>> "$log"
echo "log_dir: $log_dir" &>> "$log"
echo "timeout: $timeout" &>> "$log"
echo "drup: $use_drup" &>> "$log"
echo "convert_to_lrup: $convert" &>> "$log"
echo "full_check: $full_check" &>> "$log"
echo "best_effort: $best_effort" &>> "$log"
echo "decomp_exe: $decomp_exe" &>> "$log"

#############
## run pal ##
#############
echo "Begin execution" &>> "$log"

# There might be more pals than solvers to fill up the reroute matrix.
# Only run first and last pass for original solvers.
if (( $id < $num_solvers )); then

    echo "wait until proof is finished.." &>> "$log"
    start=$(date +%s.%N)
    until [[ $(find -O3 $palrup_path/$dir_hierarchy/$id -name $fragment_file_name -o -name $fragment_file_name.xz -o -name $fragment_file_name.vg 2>/dev/null) ]]; do
        check_short_timeout "wait until proof is finished.." $start
        sleep 0.1;
    done
    end=$(date +%s.%N)
    elapsed=$( echo "$end - $start" | bc )
    echo "FP_WC_WAIT_TIME=$elapsed" &>> "$log"

    fragment_path="$palrup_path/$dir_hierarchy/$id/$fragment_file_name"

    ## check which decompression has to be used, if any
    if   [[ -f "$fragment_path" ]]; then
        echo "READ_PALRUP_SIZE=$(wc -c $fragment_path)" &>> "$log"
    elif [[ -f "$fragment_path.xz" ]]; then
        ## decompress xz
        echo "Found .xz fragment" &>> "$log"
        echo "READ_PALRUP_SIZE=$(wc -c $fragment_path.xz)" &>> "$log"
        echo "create pipe at $fragment_path" &>> "$log"
        mkfifo "$fragment_path"
        cmd="xz -d -k -c -T 1 $fragment_path.xz"
        echo "run $cmd > $fragment_path &" &>> "$log"
        $cmd > $fragment_path &
        echo "started decompression" &>> "$log"
    elif [[ -f "$fragment_path.vg" && -f $decomp_exe ]]; then
        ## decompress vg
        echo "Found .vg fragment" &>> "$log"
        echo "READ_PALRUP_SIZE=$(wc -c $fragment_path.vg)" &>> "$log"
        echo "create pipe at $fragment_path" &>> "$log"
        mkfifo "$fragment_path"
        ## vg command
        cmd="$decomp_exe decode $fragment_path.vg $fragment_path"
        echo "run $cmd &" &>> "$log"
        $cmd &
        echo "started decompression" &>> "$log"
    else
        echo "Error while coosing decompression. Has a valid decompression executable been given?" &>> "$log"
        res=1
        check_res
    fi

    # run local check
    local_check="palrup_local_check_fast_rup"
    if [[ $convert -gt 0 ]]; then local_check="palrup_local_check"; fi  # conversion is necessary
    cmd="./build/$local_check \
    -formula-path=$formula_path -palrup-path=$palrup_path \
    -working-path=$working_path -num-solvers=$num_solvers \
    -pal-id=$id -read-buffer-KB=$read_buffer_size \
    -redist-strat=$redist_strat -write-buffer-KB=$write_buffer_size \
    -merge-buffer-KB=$merge_buffer_size -q-size-KB=$q_size \
    -q-alpha=$q_alpha -palrup-binary=$palrup_binary \
    -drup=$use_drup -convert-to-lrup=$convert"

    echo "run $cmd" &>> "$log"
    start=$(date +%s.%N)
    $cmd &>> "$log"
    res=$?
    end=$(date +%s.%N)
    elapsed=$( echo "$end - $start" | bc )
    if [[ -p "$fragment_path" ]]; then rm $fragment_path; fi
    check_res
    echo "WRITTEN_PROXY_SIZE=$(wc -c $working_path/$dir_hierarchy/$id/out.palrup_proxy)" &>> "$log"
    if [[ $convert -eq 1 ]]; then
        echo "WRITTEN_PALRUP_SIZE=$(wc -c $palrup_path/$dir_hierarchy/$id/out.palrup)" &>> "$log"
    fi
    echo "FP_WC_TIME=$elapsed" &>> "$log"
    echo "Finished first pass" &>> "$log"

else
    echo "Skip first pass" &>> "$log"
fi

if [[ $full_check -eq 0 ]]; then
    echo "clean up hash of local proof fragment in $palrup_path/$dir_hierarchy/$id" &>> "$log"
    rm $palrup_path/$dir_hierarchy/$id/$fragment_file_name.hash 2>/dev/null
    finish
fi

# count expected inputs
offset=$((($id/$root_ceil)*$root_ceil))
expected_proxy=$(for i in $(seq 0 $(($root_ceil-1))); do if [[ $(($offset+$i)) -lt $num_solvers ]]; then echo "$i"; fi; done | wc -l)
echo "expect $expected_proxy proxy files in $working_path/$dir_hierarchy/" &>> "$log"

# wait until conditions for reroute are met
echo "wait until conditions for reroute are met.." &>> "$log"
start=$(date +%s.%N)
until [[ $(find -O3 $working_path/$dir_hierarchy/ -name out.palrup_proxy 2>/dev/null | wc -l) -ge $expected_proxy ]]; do
    check_timeout "wait until conditions for reroute are met.."
    sleep 0.1;
done
end=$(date +%s.%N)
elapsed=$( echo "$end - $start" | bc )
echo "RR_WC_WAIT_TIME=$elapsed" &>> "$log"

# run redistribute
if [[ $expected_proxy == "0" ]]; then
    # skip reroute if nothing is done regardless
    cp build/out.palrup_import.dummy $working_path/$dir_hierarchy/$id/out.palrup_import
else
    cmd="./build/palrup_redistribute \
    -working-path=$working_path -num-solvers=$num_solvers \
    -pal-id=$id -read-buffer-KB=$read_buffer_size \
    -write-buffer-KB=$write_buffer_size -redist-strat=$redist_strat"
    
    echo "run $cmd" &>> "$log"
    start=$(date +%s.%N)
    $cmd &>> "$log"
    res=$?
    end=$(date +%s.%N)
    elapsed=$( echo "$end - $start" | bc )
    check_res
    echo "WRITTEN_IMPORT_SIZE=$(wc -c $working_path/$dir_hierarchy/$id/out.palrup_import)" &>> "$log"
    echo "RR_WC_TIME=$elapsed" &>> "$log"
    echo "Finished reroute" &>> "$log"
fi

if (( $id < $num_solvers )); then

    # enumerate relevant pal directories
    column=$(($id%$root_ceil))
    dirs=($( for i in $(seq 0 $(($root_ceil-1))); do read_id=$((($i*$root_ceil)+column)); echo "$working_path/$(($read_id/$root_ceil))/$read_id"; done ))

    # wait until conditions for last pass are met
    echo "wait until conditions for last pass are met.." &>> "$log"
    start=$(date +%s.%N)
    until [[ $(find -O3 ${dirs[@]} -name out.palrup_import 2>/dev/null | wc -l) -ge $root_ceil ]]; do
        check_timeout "wait until conditions for last pass are met.."
        sleep 0.1;
    done
    end=$(date +%s.%N)
    elapsed=$( echo "$end - $start" | bc )
    echo "LP_WC_WAIT_TIME=$elapsed" &>> "$log"

    if   [[ -f "$fragment_path" ]]; then :;
    elif [[ -f "$fragment_path.xz" ]]; then
        ## decompress xz
        echo "Found .xz fragment" &>> "$log"
        echo "create pipe at $fragment_path" &>> "$log"
        mkfifo "$fragment_path"
        cmd="xz -d -k -c -T 1 $fragment_path.xz"
        echo "run $cmd > $fragment_path &" &>> "$log"
        $cmd > $fragment_path &
        echo "started decompression" &>> "$log"
    elif [[ -f "$fragment_path.vg" && -f $decomp_exe ]]; then
        ## decompress vg
        echo "Found .vg fragment" &>> "$log"
        echo "create pipe at $fragment_path" &>> "$log"
        mkfifo "$fragment_path"
        ## vg command
        cmd="$decomp_exe decode $fragment_path.vg $fragment_path"
        echo "run $cmd &" &>> "$log"
        $cmd &
        echo "started decompression" &>> "$log"
    else
        echo "Error while coosing decompression. Has a valid decompression executable been given?" &>> "$log"
        res=1
        check_res
    fi

    # run confirm
    cmd="./build/palrup_confirm \
    -palrup-path=$palrup_path -working-path=$working_path \
    -num-solvers=$num_solvers -pal-id=$id -read-buffer-KB=$read_buffer_size \
    -redist-strat=$redist_strat -palrup_binary=$palrup_binary \
    -drup=$use_drup"

    echo "run $cmd" &>> "$log" &>> "$log"
    start=$(date +%s.%N)
    $cmd &>> "$log"
    res=$?
    end=$(date +%s.%N)
    elapsed=$( echo "$end - $start" | bc )
    if [[ -p "$fragment_path" ]]; then rm $fragment_path; fi
    check_res
    echo "LP_WC_TIME=$elapsed" &>> "$log"
    echo "Finished last pass" &>> "$log"

    # clean up proof
    echo "clean up hash of local proof fragment in $palrup_path/$dir_hierarchy/$id" &>> "$log"
    rm $palrup_path/$dir_hierarchy/$id/$fragment_file_name.hash

else
    echo "Skip last pass" &>> "$log"
    finish
fi

finish
