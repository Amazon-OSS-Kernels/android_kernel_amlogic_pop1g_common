WORKSPACE=./

function fetch_gerrit_patch()
{
    ## init repo manifest informations
    H=/tmp/$(whoami)
    NOW_TIME=`date +%y%m%d-%H%M%S`
    TM=${H}/manifest_${NOW_TIME}.txt
    SRC=${H}/src_${NOW_TIME}.txt
    PTH=${H}/pth_${NOW_TIME}.txt
    S=${H}/s_${NOW_TIME}.txt
    P=${H}/p_${NOW_TIME}.txt
    F=${H}/f_${NOW_TIME}.txt
    G=${H}/g_${NOW_TIME}.txt

    mkdir -p ${H}
    grep "<project" $WORKSPACE/.repo/manifests/google_partner_ref.xml  >> ${TM}
    grep "<project" $WORKSPACE/.repo/manifests/default.xml  >> ${TM}

    cut -f 2 -d '=' ${TM} > ${SRC}
    cut -f 2 -d '"' ${SRC} > ${S}
    cut -f 3 -d '=' ${TM} > ${PTH}
    cut -f 2 -d '"' ${PTH} > ${P}
    paste ${P} ${S} > ${F}
    sed -e 's/[[:space:]][[:space:]]*/;/g' ${F} > ${G}
    rm -rf ${TM} ${SRC} ${PTH} ${S} ${P}
    
    # start cherrypick
    commit=$1
    cur_path=`pwd`
    #echo $cur_path
    echo $commit
    #if [ "$2" == "amlogic_ref" ]; then
    #	server_name=shuide.chen@scgit.amlogic.com
    #fi
    #if [ "$2" == "out_ref" ]; then
    	server_name=shuide.chen@aml-code-master.amlogic.com
    #fi

    echo "server_name: $server_name"
    project=$(ssh -p 29418 $server_name gerrit query $commit | grep 'project:' | sed 's/.*project:\s*\(\S*\).*/\1/g' | sed 's/^acos\///')
    if [ $? != 0 ]; then
        echo "patchset num $commit is error. We can not find it. It may be moved."
        exit 1
    fi
    echo "patch of  $project"
    
    echo $2
    project2=${project#*/}
    echo "patch2 of  $project2"
    

    if [ "${project}" != "platform/manifest" ]; then
        while read -r src dst; do
            C=$((C+1))
            echo ${src}
            name=$(echo ${src} | cut -f 1 -d ';')
            path_n=$(echo ${src} | cut -f 2 -d ';')
            #echo "name: ${name}, path_n: ${path_n}, project: ${project}, project2: ${project2}"
            if [ ${name} == ${project} -o  ${name} == ${project2} ]; then
                echo "here name: ${name}, path_n: ${path_n}"
                D=1
                cd $WORKSPACE/${path_n}
                if [ $? != 0 -o "${path_n}" == "pdk" -o "${path_n}" == "pdk-fs" ]; then
                    echo "We can not find the directory: $WORKSPACE/${path_n}"
                	if [[ ${name:0:8} -eq "platform" ]]
					then
  						name=${name#*/}
        		    	echo "name2: ${name}"
					fi
                	cd $WORKSPACE/${name}
                	if [ $? != 0 ]; then
                    	echo "We can not find the directory: $WORKSPACE/${name}"
                    	cd $cur_path
                    	return 1
                	fi
                fi
                refId=$(ssh -p 29418 $server_name gerrit query --current-patch-set $commit | grep ' ref:' | awk '{print $2}')
                echo "Newest refereceID $refId"
                patchSetNum=${refId##*/}
                echo $patchSetNum
                echo "ssh://$server_name:29418/$project $refId"
                git fetch ssh://$server_name:29418/$project $refId && git cherry-pick FETCH_HEAD
                if [ $? != 0 ]; then
                    echo "auto cherry-pick error, please fix it."
                    cd $cur_path
                    return 1
                fi
                break
            fi
        done < ${G}
    
        if [ $D != 1 ]; then
            echo "Sorry, we can not find ${project} in this xml"
            cd $cur_path
            return 1
        fi
    fi
    cd $cur_path
    #echo "after $cur_path"
    return 0
}


echo "start setup code "
##########################################################################
#functions.
##########################################################################

for i in $*; do
    echo $i
    fetch_gerrit_patch $i
done
