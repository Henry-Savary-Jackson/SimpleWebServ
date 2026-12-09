import { useContext, useEffect } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider";
import { listDirectory, webroot } from "../../utils/RequestUtils";
import FileElement  from "../directory_manager/FileElement";
import { Stack } from "react-bootstrap";
import { useCookies } from "react-cookie";
import AddFileForm from "../directory_manager/AddFileForm";
import useFileModal from "../../hooks/useFileModal";
import useFileTree from "../../hooks/useFileTree";
import AlertsRenderer from "../AlertsRenderer";



function DirectoryManager() {
    let [cookies, setCookie, removeCookie] = useCookies()
    const {  addFiles } = useFileTree()
    const { show, current_name,current_path } = useFileModal()
    let username = cookies.username
    useEffect(() => {
        let ignore = false // closure flag flipped by cleanup
        listDirectory(webroot).then((files)=>{
            if (!ignore){
                addFiles([],files )
            }
        })
        return ()=>{ignore=true}
    }, [])

    return <>
        <AlertsRenderer />
        <AddFileForm show={show} name={current_name} filePath={current_path} />
        <Stack direction="vertical"><h1 style={{width:"100%",justifyContent:"center"}}>Hello {username}</h1>
            <FileElement path={[]} />
        </Stack></>
}
export default DirectoryManager
