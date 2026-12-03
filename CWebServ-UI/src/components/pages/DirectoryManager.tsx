import { useContext, useEffect } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider";
import { listDirectory, webroot } from "../../utils/RequestUtils";
import FileElement from "../directory_manager/FileElement";
import { Stack } from "react-bootstrap";
import { useCookies } from "react-cookie";
import AddFileForm from "../directory_manager/AddFileForm";
import { FileModalContext } from "../../providers/AddFileModalProvider";



function DirectoryManager() {
    let [cookies, setCookie, removeCookie] = useCookies()
    const { file_tree, addFiles } = useContext(FileTreeContext)
    const { show, current_path } = useContext(FileModalContext)
    let username = cookies.username
    useEffect(() => {
        async function fetchFiles() {
            let files = await listDirectory(webroot, "")
            addFiles(webroot, files)
        }
        fetchFiles()
    }, [])

    return <>
        <AddFileForm show={show} filePath={current_path} />
        <Stack direction="vertical"><h1 style={{width:"100%",justifyContent:"center"}}>Hello {username}</h1>
            <FileElement path={webroot} />
        </Stack></>
}
export default DirectoryManager
